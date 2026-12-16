/*
 * Selector ports. See selector_port.h.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "selector_port.h"

#define PORT_RX_BUF 256
#define PORT_TX_BUF 256
#define PORT_TASK_STACK 4096
#define PORT_TASK_PRIO 5
#define PORT_READ_TIMEOUT_MS 10 // at least one tick: also bounds the supervision latency
#define DROP_LOG_PERIOD_MS 1000

struct selector_port
{
    selector_port_cfg_t cfg;
    const char *tag;
    selector_framer_t framer;
    selector_port_stats_t stats;
    uint32_t decode_drops[SELECTOR_DROP_REASON_COUNT];
    uint32_t drops_logged;
    uint32_t last_drop_log_ms;
    uint32_t drops_reported[SELECTOR_DROP_REASON_COUNT]; // panel role: corruption drops already seen by panel_report_drops()
    bool link_up;
    uint32_t last_valid_ms;

    // Selector role (faces the central)
    uint8_t cached_keys;
    selector_screen_t last_screen;
    // Reply gate: written by the bridge task, read by the port task. A single byte, so no lock.
    volatile bool reply_gate_open;
    // Drop events wanted (a replay is running): written by the bridge task, sampled by the port task
    volatile bool drop_events;
    // Suspend (jig run owns the UART): written by the caller of selector_port_set_suspended(), read by the
    // port task. parked is set by the port task once it no longer touches the UART.
    volatile bool suspend_req;
    volatile bool parked;

    // Host role (faces the real selector)
    selector_screen_t screen;
    bool screen_valid;
    uint8_t backlight;
    bool backlight_set;
    bool backlight_dirty;
    selector_msg_t beep;
    bool beep_pending;
    bool screen_dirty;       // the screen changed (or the selector came back): send it
    uint32_t screen_tx_ms;   // when the screen was last sent
    uint8_t last_keys;
    bool keys_known;
    uint8_t host_sent_func; // host role: function of the frame whose reply is awaited

    // Frame tap: last frame logged per direction (0 = RX, 1 = TX), to skip repeats
    struct
    {
        uint8_t bytes[SELECTOR_MAX_FRAME];
        uint8_t len;
        uint32_t repeats; // identical frames skipped since it was logged
    } tap_last[2];
    uint32_t tap_gen;
};

// true = the tap logs a frame only when it differs from the previous one in the same direction
// (the screen and the idle key replies repeat every 100 ms), false = log every frame
static volatile bool s_tap_changes_only = true;
static volatile bool s_tap = false;
static volatile uint32_t s_tap_gen; // bumped each time the tap is turned on: forgets the last frames

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void selector_port_set_tap(bool on)
{
    if (on)
    {
        s_tap_gen++; // the first frame after turning the tap on is always shown
    }
    s_tap = on;
}

bool selector_port_get_tap(void)
{
    return s_tap;
}

void selector_port_set_tap_changes_only(bool on)
{
    s_tap_gen++; // forget the last frames, so the next one is always shown
    s_tap_changes_only = on;
}

bool selector_port_get_tap_changes_only(void)
{
    return s_tap_changes_only;
}

// dir is "RX" or "TX"
static void port_tap(selector_port_t *p, const char *dir, const uint8_t *buf, size_t len)
{
    if (!s_tap)
    {
        return;
    }

    uint32_t skipped = 0;
    if (p->tap_gen != s_tap_gen)
    {
        memset(p->tap_last, 0, sizeof(p->tap_last));
        p->tap_gen = s_tap_gen;
    }
    if (s_tap_changes_only)
    {
        __typeof__(p->tap_last[0]) *last = &p->tap_last[dir[0] == 'T' ? 1 : 0];
        if (last->len == len && memcmp(last->bytes, buf, len) == 0)
        {
            last->repeats++;
            return;
        }
        skipped = last->repeats;
        memcpy(last->bytes, buf, len);
        last->len = (uint8_t)len;
        last->repeats = 0;
    }

    char line[SELECTOR_MAX_FRAME * 3 + 1];
    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 4 < sizeof(line); i++)
    {
        pos += (size_t)snprintf(&line[pos], sizeof(line) - pos, "%02X ", buf[i]);
    }
    line[pos] = '\0';
    if (skipped > 0)
    {
        ESP_LOGI(p->tag, "%s %s(the previous %s frame repeated %u more times)", dir, line, dir, (unsigned)skipped);
    }
    else
    {
        ESP_LOGI(p->tag, "%s %s", dir, line);
    }
}

static esp_err_t port_uart_init(const selector_port_cfg_t *cfg)
{
    const uart_config_t uc = {
        .baud_rate = (int)cfg->baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_driver_install(cfg->uart, PORT_RX_BUF, PORT_TX_BUF, 0, NULL, 0);
    if (err != ESP_OK)
    {
        return err;
    }
    err = uart_param_config(cfg->uart, &uc);
    if (err == ESP_OK)
    {
        err = uart_set_pin(cfg->uart, cfg->tx_pin, cfg->rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    if (err == ESP_OK && cfg->tx_invert)
    {
        err = uart_set_line_inverse(cfg->uart, UART_SIGNAL_TXD_INV);
    }
    if (err != ESP_OK)
    {
        uart_driver_delete(cfg->uart);
    }
    return err;
}

// Returns false when the bridge queue did not take the event (zero wait)
static bool port_send_evt(selector_port_t *p, const selector_evt_t *evt)
{
    if (xQueueSend(p->cfg.to_bridge, evt, 0) != pdTRUE)
    {
        p->stats.queue_full++;
        return false;
    }
    return true;
}

static selector_side_t port_side(const selector_port_t *p)
{
    return p->cfg.role == SELECTOR_ROLE_SELECTOR ? SELECTOR_SIDE_CENTRAL : SELECTOR_SIDE_SELECTOR;
}

static void port_set_link(selector_port_t *p, bool up)
{
    if (p->link_up == up)
    {
        return;
    }
    p->link_up = up;
    p->stats.link_up = up;
    p->stats.link_changes++;

    selector_evt_t evt;
    memset(&evt, 0, sizeof(evt));
    evt.type = SELECTOR_EVT_LINK;
    evt.side = port_side(p);
    evt.up = up;
    port_send_evt(p, &evt);
    ESP_LOGI(p->tag, "Link %s", up ? "UP" : "DOWN");
}

static uint32_t port_drop_total(const selector_port_t *p)
{
    uint32_t total = 0;
    for (int i = 1; i < SELECTOR_DROP_REASON_COUNT; i++)
    {
        total += p->framer.drops[i] + p->decode_drops[i];
    }
    return total;
}

// Logs dropped frames at most once per DROP_LOG_PERIOD_MS
static void port_check_drops(selector_port_t *p, uint32_t now)
{
    uint32_t total = port_drop_total(p);
    if (total == p->drops_logged || (uint32_t)(now - p->last_drop_log_ms) < DROP_LOG_PERIOD_MS)
    {
        return;
    }
    p->drops_logged = total;
    p->last_drop_log_ms = now;
    ESP_LOGW(p->tag, "Dropped frames (total %u): size=%u stop=%u cks=%u id=%u len=%u func=%u partial=%u",
             (unsigned)total,
             (unsigned)(p->framer.drops[SELECTOR_DROP_BAD_SIZE] + p->decode_drops[SELECTOR_DROP_BAD_SIZE]),
             (unsigned)(p->framer.drops[SELECTOR_DROP_BAD_STOP] + p->decode_drops[SELECTOR_DROP_BAD_STOP]),
             (unsigned)(p->framer.drops[SELECTOR_DROP_BAD_CHECKSUM] + p->decode_drops[SELECTOR_DROP_BAD_CHECKSUM]),
             (unsigned)(p->framer.drops[SELECTOR_DROP_BAD_ID] + p->decode_drops[SELECTOR_DROP_BAD_ID]),
             (unsigned)(p->framer.drops[SELECTOR_DROP_BAD_LENGTH] + p->decode_drops[SELECTOR_DROP_BAD_LENGTH]),
             (unsigned)(p->framer.drops[SELECTOR_DROP_UNKNOWN_FUNCTION] + p->decode_drops[SELECTOR_DROP_UNKNOWN_FUNCTION]),
             (unsigned)(p->framer.drops[SELECTOR_DROP_PARTIAL_TIMEOUT] + p->decode_drops[SELECTOR_DROP_PARTIAL_TIMEOUT]));
}

void selector_port_set_reply_gate(selector_port_t *p, bool open)
{
    if (p != NULL && p->cfg.role == SELECTOR_ROLE_SELECTOR)
    {
        p->reply_gate_open = open;
    }
}

void selector_port_set_drop_events(selector_port_t *p, bool on)
{
    if (p != NULL && p->cfg.role == SELECTOR_ROLE_SELECTOR)
    {
        p->drop_events = on;
    }
}

bool selector_port_set_suspended(selector_port_t *p, bool suspend, uint32_t wait_ms)
{
    if (p == NULL || p->cfg.role != SELECTOR_ROLE_SELECTOR)
    {
        return false;
    }
    p->suspend_req = suspend;
    uint32_t waited = 0;
    while (p->parked != suspend)
    {
        if (waited >= wait_ms)
        {
            return false;
        }
        vTaskDelay(1);
        waited += portTICK_PERIOD_MS;
    }
    return true;
}

void selector_port_get_stats(const selector_port_t *p, selector_port_stats_t *out)
{
    *out = p->stats;
    for (int i = 0; i < SELECTOR_DROP_REASON_COUNT; i++)
    {
        out->drops[i] = p->framer.drops[i] + p->decode_drops[i];
    }
}

// ─── Selector role (faces the central) ──────────────────────────────────────

// Upstream key state from the bridge only updates the cache: nothing is sent unsolicited
static void panel_drain(selector_port_t *p)
{
    selector_msg_t m;
    while (xQueueReceive(p->cfg.from_bridge, &m, 0) == pdTRUE)
    {
        if (m.type == SELECTOR_MSG_KEYS)
        {
            p->cached_keys = m.u.keys.pressed;
        }
    }
}

// Waits until deadline_us (esp_timer time). The coarse part sleeps, but the FreeRTOS tick is
// 10 ms, so the last ticks are a busy wait to keep the delay accurate.
static void port_wait_until(int64_t deadline_us)
{
    const int64_t tick_us = 1000000 / configTICK_RATE_HZ;
    int64_t remaining = deadline_us - esp_timer_get_time();

    if (remaining > 2 * tick_us)
    {
        vTaskDelay((TickType_t)(remaining / tick_us - 1)); // leave a tick for the wake-up jitter
    }
    while (esp_timer_get_time() < deadline_us)
    {
    }
}

static void panel_handle_frame(selector_port_t *p, const selector_frame_t *frame, uint32_t now)
{
    selector_msg_t msg;
    selector_drop_reason_t reason;
    // The frame has just been completed: this is when the central stopped talking
    int64_t frame_end_us = esp_timer_get_time();

    if (selector_decode(frame, SELECTOR_DIR_DOWNSTREAM, &p->last_screen, &msg, &reason) != SELECTOR_DECODE_MSG)
    {
        p->decode_drops[reason]++;
        return;
    }

    // Reply from the cached keys, whatever the bridge does with the message, reply_delay_ms after
    // the end of the central's frame (the real selector takes about 3.5 ms). Unless the gate is
    // closed: then the central gets no reply (it keeps sending its start screen), the frame goes
    // to the bridge but does not touch the link (no session).
    bool replied = p->reply_gate_open;
    uint8_t reply_keys = 0;
    port_tap(p, "RX", frame->bytes, frame->len);
    if (replied)
    {
        if (p->cfg.reply_delay_ms > 0)
        {
            port_wait_until(frame_end_us + (int64_t)p->cfg.reply_delay_ms * 1000);
        }
        panel_drain(p);
        uint8_t reply[SELECTOR_REPLY_FRAME];
        // The reply carries the same tail as the frame it answers (0x81 or the legacy 0x51)
        size_t len = selector_encode_reply(frame->bytes[3], p->cached_keys, frame->bytes[frame->len - 1], reply);
        uart_write_bytes(p->cfg.uart, (const char *)reply, len);
        port_tap(p, "TX", reply, len);
        reply_keys = p->cached_keys;
    }

    p->stats.frames_ok++;
    p->last_valid_ms = now;
    if (replied)
    {
        // The link is an open session: it comes up with the first reply after the gate opens
        port_set_link(p, true);
    }

    if (msg.type == SELECTOR_MSG_SCREEN)
    {
        p->last_screen = msg.u.screen;
    }

    selector_evt_t evt;
    memset(&evt, 0, sizeof(evt));
    if (replied)
    {
        // Which key state the central just saw. Every reply carries the key state, whatever the
        // function, so every reply counts as a poll for macros (open questions F3, resolved). It
        // travels in the same event as the message, so the bridge handles both as one step.
        evt.replied = true;
        evt.keys = reply_keys;
    }
    evt.type = SELECTOR_EVT_MSG;
    evt.side = SELECTOR_SIDE_CENTRAL;
    evt.dir = SELECTOR_DIR_DOWNSTREAM;
    evt.msg = msg;
    port_send_evt(p, &evt);
}

// Turns new corruption drops into one SELECTOR_EVT_DROP per reason and call, so a replay can
// fail on them. want is the drop-event flag sampled once at the start of the pass, before the
// bytes of the pass were fed: a drop counts for the replay only when the flag was already set
// then, so noise from before the replay cannot fail it and the flag clearing at its end cannot
// swallow a drop. Without the flag the counters are only caught up and no event is sent, so line
// noise in the menu or the central's screens cannot load the bridge queue. A drop is marked as
// reported only when the bridge queue took its event; otherwise it stays pending (sticky) and is
// sent again by the next call.
static void panel_report_drops(selector_port_t *p, bool want)
{
    for (int i = 1; i < SELECTOR_DROP_REASON_COUNT; i++)
    {
        selector_drop_reason_t r = (selector_drop_reason_t)i;
        if (!selector_drop_is_corruption(r))
        {
            continue;
        }
        uint32_t cur = p->framer.drops[i] + p->decode_drops[i];
        if (cur == p->drops_reported[i])
        {
            continue;
        }
        if (want)
        {
            selector_evt_t evt;
            memset(&evt, 0, sizeof(evt));
            evt.type = SELECTOR_EVT_DROP;
            evt.side = SELECTOR_SIDE_CENTRAL;
            evt.reason = r;
            if (!port_send_evt(p, &evt))
            {
                continue; // queue full: still pending, tried again on the next pass
            }
        }
        p->drops_reported[i] = cur;
    }
}

static void panel_task(void *arg)
{
    selector_port_t *p = arg;
    selector_frame_t frame;
    uint8_t byte;

    while (1)
    {
        if (p->suspend_req)
        {
            // Parked: no read, no reply, no event. The UART belongs to the jig link meanwhile.
            if (!p->parked)
            {
                p->parked = true;
                if (p->link_up)
                {
                    port_set_link(p, false);
                }
            }
            vTaskDelay(pdMS_TO_TICKS(PORT_READ_TIMEOUT_MS));
            continue;
        }
        if (p->parked)
        {
            // Resume: forget whatever the jig traffic left in the driver and in the framer
            uint32_t drops[SELECTOR_DROP_REASON_COUNT];
            memcpy(drops, p->framer.drops, sizeof(drops));
            uart_flush_input(p->cfg.uart);
            selector_framer_init(&p->framer, SELECTOR_ID, p->cfg.partial_timeout_ms);
            memcpy(p->framer.drops, drops, sizeof(drops));
            p->last_valid_ms = now_ms();
            p->parked = false;
        }

        int n = uart_read_bytes(p->cfg.uart, &byte, 1, pdMS_TO_TICKS(PORT_READ_TIMEOUT_MS));
        uint32_t now = now_ms();
        bool want_drops = p->drop_events; // sampled before anything of this pass is parsed

        if (n == 1)
        {
            bool got = selector_framer_feed(&p->framer, byte, now, &frame);
            // Corruption found while resynchronizing is queued before the recovered frame's events,
            // so a replay that ends on that frame has already seen it
            panel_report_drops(p, want_drops);
            while (got)
            {
                panel_handle_frame(p, &frame, now);
                got = selector_framer_next(&p->framer, &frame);
            }
        }
        else
        {
            panel_drain(p);
            selector_framer_poll_timeout(&p->framer, now); // a frame cut off before a silence
        }

        port_check_drops(p, now);
        panel_report_drops(p, want_drops);
        // Session over: the gate was closed (flag written by the bridge task, polled here so the
        // event comes from this task), or no valid frame for the link timeout
        if (p->link_up && (!p->reply_gate_open || (uint32_t)(now - p->last_valid_ms) > p->cfg.link_timeout_ms))
        {
            port_set_link(p, false);
        }
    }
}

// ─── Host role (faces the real selector) ────────────────────────────────────

static void host_drain(selector_port_t *p)
{
    selector_msg_t m;
    while (xQueueReceive(p->cfg.from_bridge, &m, 0) == pdTRUE)
    {
        switch (m.type)
        {
        case SELECTOR_MSG_SCREEN:
            // The central repeats its screen every 100 ms: only a change is worth a frame
            if (!p->screen_valid || memcmp(&p->screen, &m.u.screen, sizeof(p->screen)) != 0)
            {
                p->screen = m.u.screen;
                p->screen_dirty = true;
            }
            p->screen_valid = true;
            break;
        case SELECTOR_MSG_BEEP:
            p->beep = m;
            p->beep_pending = true;
            break;
        case SELECTOR_MSG_BACKLIGHT:
            p->backlight = m.u.backlight.level;
            p->backlight_set = true;
            p->backlight_dirty = true;
            break;
        default:
            break;
        }
    }
}

// Sends one frame and returns its length. Keys are only reported in the reply to a screen or a
// poll, so the key poll is the default frame: a screen is sent only when it changed or has not
// been sent for refresh_ms, and a beep or a new backlight level goes out first. While the
// selector is not answering (or there is no screen yet) only the poll is sent.
static size_t host_send_next(selector_port_t *p, uint32_t now)
{
    selector_msg_t m;
    uint8_t out[SELECTOR_MAX_FRAME];

    memset(&m, 0, sizeof(m));
    m.type = SELECTOR_MSG_POLL;
    if (p->link_up && p->screen_valid)
    {
        if (p->beep_pending)
        {
            m = p->beep;
            p->beep_pending = false;
        }
        else if (p->backlight_dirty)
        {
            m.type = SELECTOR_MSG_BACKLIGHT;
            m.u.backlight.level = p->backlight;
            p->backlight_dirty = false;
        }
        else if (p->screen_dirty || (uint32_t)(now - p->screen_tx_ms) >= p->cfg.refresh_ms)
        {
            m.type = SELECTOR_MSG_SCREEN;
            m.u.screen = p->screen;
            p->screen_dirty = false;
            p->screen_tx_ms = now;
        }
    }

    size_t len = selector_encode(&m, out);
    if (len > 0)
    {
        p->host_sent_func = out[3];
        uart_write_bytes(p->cfg.uart, (const char *)out, len);
        port_tap(p, "TX", out, len);
    }
    return len;
}

static void host_handle_frame(selector_port_t *p, const selector_frame_t *frame, uint32_t now, bool *awaiting)
{
    selector_msg_t msg;
    selector_drop_reason_t reason;
    selector_decode_result_t r = selector_decode(frame, SELECTOR_DIR_UPSTREAM, NULL, &msg, &reason);

    if (r == SELECTOR_DECODE_DROP)
    {
        p->decode_drops[reason]++;
        return;
    }

    port_tap(p, "RX", frame->bytes, frame->len);
    p->stats.frames_ok++;
    p->last_valid_ms = now;
    // Every reply echoes the function it answers. A late reply to an earlier frame (a screen the
    // selector was still redrawing) must not end the wait for the reply to the frame sent since
    if (frame->len > 3 && frame->bytes[3] == p->host_sent_func)
    {
        *awaiting = false;
    }

    if (!p->link_up)
    {
        port_set_link(p, true);
        // The selector may have been reset or replugged: send the backlight and the screen
        // again and report the key state once
        p->backlight_dirty = p->backlight_set;
        p->screen_dirty = true;
        p->keys_known = false;
    }

    if (r == SELECTOR_DECODE_MSG && (!p->keys_known || msg.u.keys.pressed != p->last_keys))
    {
        p->keys_known = true;
        p->last_keys = msg.u.keys.pressed;

        selector_evt_t evt;
        memset(&evt, 0, sizeof(evt));
        evt.type = SELECTOR_EVT_MSG;
        evt.side = SELECTOR_SIDE_SELECTOR;
        evt.dir = SELECTOR_DIR_UPSTREAM;
        evt.msg = msg;
        port_send_evt(p, &evt);
    }
}

static void host_task(void *arg)
{
    selector_port_t *p = arg;
    selector_frame_t frame;
    uint8_t byte;
    bool awaiting = false;
    uint32_t deadline = 0;
    uint32_t next_slot = now_ms();

    while (1)
    {
        host_drain(p);

        // One request at a time: the next frame goes out when the reply to the previous one
        // is complete (or timed out) and its slot has come
        uint32_t now = now_ms();
        if (!awaiting && (int32_t)(now - next_slot) >= 0)
        {
            // Fixed rate: the loop wakes up to one tick late, so scheduling from "now" would
            // stretch the period
            uint32_t period = p->link_up ? p->cfg.poll_ms : p->cfg.down_poll_ms;
            next_slot += period;
            if ((int32_t)(now - next_slot) >= 0)
            {
                next_slot = now + period; // fell behind (a long screen frame): do not send a burst
            }
            size_t len = host_send_next(p, now);
            uint32_t airtime_ms = (uint32_t)((len * 10 * 1000 + p->cfg.baud - 1) / p->cfg.baud);
            awaiting = true;
            uint32_t reply_ms = p->cfg.reply_timeout_ms;
            if (p->host_sent_func == SELECTOR_FUNC_SCREEN && p->cfg.screen_reply_timeout_ms > 0)
            {
                reply_ms = p->cfg.screen_reply_timeout_ms;
            }
            deadline = now + airtime_ms + reply_ms;
        }

        int n = uart_read_bytes(p->cfg.uart, &byte, 1, pdMS_TO_TICKS(PORT_READ_TIMEOUT_MS));
        now = now_ms();
        if (n == 1)
        {
            bool got = selector_framer_feed(&p->framer, byte, now, &frame);
            while (got)
            {
                host_handle_frame(p, &frame, now, &awaiting);
                got = selector_framer_next(&p->framer, &frame);
            }
        }

        if (awaiting && (int32_t)(now - deadline) >= 0)
        {
            awaiting = false;
            p->stats.reply_timeouts++;
        }

        port_check_drops(p, now);
        if (p->link_up && (uint32_t)(now - p->last_valid_ms) > p->cfg.link_timeout_ms)
        {
            port_set_link(p, false);
        }
    }
}

selector_port_t *selector_port_start(const selector_port_cfg_t *cfg)
{
    selector_port_t *p = calloc(1, sizeof(*p));
    if (p == NULL)
    {
        return NULL;
    }
    p->cfg = *cfg;
    p->tag = cfg->role == SELECTOR_ROLE_SELECTOR ? "SEL_PANEL" : "SEL_HOST";
    selector_framer_init(&p->framer, SELECTOR_ID, cfg->partial_timeout_ms);
    memset(p->last_screen.row, ' ', sizeof(p->last_screen.row));
    p->cached_keys = 0;
    p->reply_gate_open = !cfg->reply_gate_closed;

    esp_err_t err = port_uart_init(cfg);
    if (err != ESP_OK)
    {
        ESP_LOGE(p->tag, "UART%d init failed: %s", (int)cfg->uart, esp_err_to_name(err));
        free(p);
        return NULL;
    }

    bool selector_role = cfg->role == SELECTOR_ROLE_SELECTOR;
    if (xTaskCreate(selector_role ? panel_task : host_task,
                    selector_role ? "sel_panel" : "sel_host",
                    PORT_TASK_STACK, p, PORT_TASK_PRIO, NULL) != pdPASS)
    {
        ESP_LOGE(p->tag, "Task create failed");
        uart_driver_delete(cfg->uart);
        free(p);
        return NULL;
    }

    ESP_LOGI(p->tag, "Started on UART%d (TX GPIO%d, RX GPIO%d, %u baud)",
             (int)cfg->uart, cfg->tx_pin, cfg->rx_pin, (unsigned)cfg->baud);
    return p;
}
