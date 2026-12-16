/*
 * Selector bridge: queues, ports and the translator task. See selector_bridge.h.
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "selector_bridge.h"
#include "selector_macro.h"

#define TAG "SELECTOR"

// UART2 faces the central (DUT), UART1 faces the real selector
#define CENTRAL_UART UART_NUM_2
#define CENTRAL_TX_PIN 17
#define CENTRAL_RX_PIN 16
#define SELECTOR_UART UART_NUM_1
#define SELECTOR_TX_PIN 25
#define SELECTOR_RX_PIN 26
#define SELECTOR_BAUD 9600

#define PARTIAL_TIMEOUT_MS 25
#define LINK_TIMEOUT_MS 500
// Host side. The selector has no no-host timeout (a screen stays on forever), so screens are only
// sent on change plus a slow refresh; keys are sampled by a poll about every POLL_MS because a
// press needs ~20-30 ms of contact and shorter intervals catch most quick taps (measured).
#define POLL_MS 40
#define DOWN_POLL_MS 100
#define REFRESH_MS 1000
#define REPLY_TIMEOUT_MS 30 // measured: the reply starts 3-4 ms after the frame and takes 8 ms
// A changed screen keeps the selector busy redrawing: its reply was seen about 50 ms after the end
// of the frame (bench capture), so the wait is longer. Sending the next frame (a beep) earlier
// lost it.
#define SCREEN_REPLY_TIMEOUT_MS 120

// Central side: delay between the end of the central's frame and the start of the Prog's reply.
// The real selector answers 3-4 ms after the frame (measured); some centrals need a longer gap.
// 0 = reply at once. Keep it well under the central's reply deadline (not measured yet).
#define CENTRAL_REPLY_DELAY_MS 0

#define BRIDGE_TASK_STACK 4096
#define BRIDGE_TASK_PRIO 4
// Both ports and drop events share this queue, so it is deeper than the port queues
#define BRIDGE_IN_DEPTH 16
#define PORT_IN_DEPTH 8

static QueueHandle_t s_bridge_in;   // selector_evt_t, from both ports
static QueueHandle_t s_panel_in;    // selector_msg_t, to the port facing the central
static QueueHandle_t s_selector_in; // selector_msg_t, to the port facing the real selector
static selector_port_t *s_panel;
static selector_port_t *s_selector;
static const selector_translator_t *s_tr;
static uint32_t s_queue_full;

uint32_t selector_bridge_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void selector_bridge_emit(selector_dir_t dir, const selector_msg_t *msg)
{
    QueueHandle_t q;

    if (dir == SELECTOR_DIR_DOWNSTREAM)
    {
        if (msg->type != SELECTOR_MSG_SCREEN && msg->type != SELECTOR_MSG_BEEP &&
            msg->type != SELECTOR_MSG_BACKLIGHT)
        {
            return;
        }
        q = s_selector_in;
    }
    else
    {
        if (msg->type != SELECTOR_MSG_KEYS)
        {
            return;
        }
        q = s_panel_in;
    }

    if (q == NULL || xQueueSend(q, msg, 0) != pdTRUE)
    {
        s_queue_full++;
    }
}

void selector_bridge_set_reply_gate(bool open)
{
    selector_port_set_reply_gate(s_panel, open);
}

void selector_bridge_set_drop_events(bool on)
{
    selector_port_set_drop_events(s_panel, on);
}

bool selector_bridge_suspend_central(bool suspend, uint32_t wait_ms)
{
    return selector_port_set_suspended(s_panel, suspend, wait_ms);
}

// ─── Identity translator ────────────────────────────────────────────────────

static void identity_on_msg(void *ctx, selector_dir_t dir, const selector_msg_t *msg)
{
    (void)ctx;
    selector_bridge_emit(dir, msg);
}

static const selector_translator_t s_identity = {
    .ctx = NULL,
    .on_msg = identity_on_msg,
    .on_link = NULL,
    .on_mode = NULL,
    .on_tick = NULL,
    .on_reply = NULL,
};

const selector_translator_t *selector_tr_identity(void)
{
    return &s_identity;
}

// ─── Bridge task ────────────────────────────────────────────────────────────

static void bridge_dispatch(const selector_evt_t *evt)
{
    switch (evt->type)
    {
    case SELECTOR_EVT_MSG:
        // A frame the panel port replied to: the reply and its message are one step, so a
        // translator that ends on the reply sees the message right after, with nothing in between
        if (evt->replied && s_tr->on_reply != NULL)
        {
            s_tr->on_reply(s_tr->ctx, evt->keys);
        }
        if (s_tr->on_msg != NULL)
        {
            s_tr->on_msg(s_tr->ctx, evt->dir, &evt->msg);
        }
        break;
    case SELECTOR_EVT_LINK:
        if (s_tr->on_link != NULL)
        {
            s_tr->on_link(s_tr->ctx, evt->side, evt->up);
        }
        break;
    case SELECTOR_EVT_MODE:
        if (s_tr->on_mode != NULL)
        {
            s_tr->on_mode(s_tr->ctx, evt->up);
        }
        break;
    case SELECTOR_EVT_DROP:
        if (s_tr->on_drop != NULL)
        {
            s_tr->on_drop(s_tr->ctx, evt->side, evt->reason);
        }
        break;
    default:
        break;
    }
}

static void bridge_task(void *arg)
{
    selector_evt_t evt;
    uint32_t last_tick = selector_bridge_now_ms();

    if (s_tr->on_tick != NULL)
    {
        s_tr->on_tick(s_tr->ctx, last_tick); // lets the translator draw its first screen
    }

    while (1)
    {
        if (xQueueReceive(s_bridge_in, &evt, pdMS_TO_TICKS(SELECTOR_BRIDGE_TICK_MS)) == pdTRUE)
        {
            bridge_dispatch(&evt);
        }

        uint32_t now = selector_bridge_now_ms();
        if ((uint32_t)(now - last_tick) >= SELECTOR_BRIDGE_TICK_MS)
        {
            last_tick = now;
            if (s_tr->on_tick != NULL)
            {
                s_tr->on_tick(s_tr->ctx, now);
            }
        }
    }
}

bool selector_bridge_start(const selector_translator_t *translator)
{
    if (!selector_selftest())
    {
        ESP_LOGE(TAG, "Wire self-test failed");
        return false;
    }
    if (!selector_macro_selftest())
    {
        ESP_LOGE(TAG, "Macro self-test failed");
        return false;
    }

    s_tr = translator != NULL ? translator : &s_identity;
    s_bridge_in = xQueueCreate(BRIDGE_IN_DEPTH, sizeof(selector_evt_t));
    s_panel_in = xQueueCreate(PORT_IN_DEPTH, sizeof(selector_msg_t));
    s_selector_in = xQueueCreate(PORT_IN_DEPTH, sizeof(selector_msg_t));
    if (s_bridge_in == NULL || s_panel_in == NULL || s_selector_in == NULL)
    {
        ESP_LOGE(TAG, "Queue create failed");
        return false;
    }

    const selector_port_cfg_t panel_cfg = {
        .role = SELECTOR_ROLE_SELECTOR,
        .uart = CENTRAL_UART,
        .tx_pin = CENTRAL_TX_PIN,
        .rx_pin = CENTRAL_RX_PIN,
        .baud = SELECTOR_BAUD,
        .partial_timeout_ms = PARTIAL_TIMEOUT_MS,
        .link_timeout_ms = LINK_TIMEOUT_MS,
        .reply_delay_ms = CENTRAL_REPLY_DELAY_MS,
        .poll_ms = 0,
        .down_poll_ms = 0,
        .refresh_ms = 0,
        .reply_timeout_ms = 0,
        .to_bridge = s_bridge_in,
        .from_bridge = s_panel_in,
        .reply_gate_closed = s_tr->gate_closed_at_start,
        .tx_invert = SELECTOR_CENTRAL_TX_INVERT,
    };
    const selector_port_cfg_t selector_cfg = {
        .role = SELECTOR_ROLE_HOST,
        .uart = SELECTOR_UART,
        .tx_pin = SELECTOR_TX_PIN,
        .rx_pin = SELECTOR_RX_PIN,
        .baud = SELECTOR_BAUD,
        .partial_timeout_ms = PARTIAL_TIMEOUT_MS,
        .link_timeout_ms = LINK_TIMEOUT_MS,
        .reply_delay_ms = 0,
        .poll_ms = POLL_MS,
        .down_poll_ms = DOWN_POLL_MS,
        .refresh_ms = REFRESH_MS,
        .reply_timeout_ms = REPLY_TIMEOUT_MS,
        .screen_reply_timeout_ms = SCREEN_REPLY_TIMEOUT_MS,
        .to_bridge = s_bridge_in,
        .from_bridge = s_selector_in,
        .tx_invert = SELECTOR_PANEL_TX_INVERT,
    };

    s_panel = selector_port_start(&panel_cfg);
    s_selector = selector_port_start(&selector_cfg);
    if (s_panel == NULL || s_selector == NULL)
    {
        ESP_LOGE(TAG, "Port start failed");
        return false;
    }

    if (xTaskCreate(bridge_task, "sel_bridge", BRIDGE_TASK_STACK, NULL, BRIDGE_TASK_PRIO, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "Bridge task create failed");
        return false;
    }

    ESP_LOGI(TAG, "Bridge started");
    return true;
}

void selector_bridge_get_stats(selector_bridge_stats_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s_panel != NULL)
    {
        selector_port_get_stats(s_panel, &out->panel);
    }
    if (s_selector != NULL)
    {
        selector_port_get_stats(s_selector, &out->selector);
    }
    out->bridge_queue_full = s_queue_full;
}

void selector_bridge_set_tap(bool on)
{
    selector_port_set_tap(on);
}

bool selector_bridge_get_tap(void)
{
    return selector_port_get_tap();
}

void selector_bridge_set_tap_changes_only(bool on)
{
    selector_port_set_tap_changes_only(on);
}

bool selector_bridge_get_tap_changes_only(void)
{
    return selector_port_get_tap_changes_only();
}
