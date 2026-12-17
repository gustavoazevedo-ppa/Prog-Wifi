/*
 * Prog menu translator. See selector_tr_menu.h.
 *
 * States: MENU (from boot, and after every exit), CENTRAL (the central's screens and the keys pass
 * through, also while a macro is recorded), REPLAY (the stored macro is sent as key states, the real
 * selector's keys are ignored), STATUS (PROGRAMMING... while the central is in master mode, planned).
 *
 * The menu does not hand the screen to the central by itself. While it shows, the panel port's reply
 * gate is closed, so the central keeps sending its start screen (the pop-up), which is stored here.
 * [ENTER CENTRAL] opens the gate. Every arrival in MENU runs the reset procedure: no replies until
 * the central shows its stored pop-up again, POPUP_RESET_WAIT_MS at most.
 * Ethernet addressing: the Ethernet IP page shows the addressing tag (DHCP / AUTOIP / STATIC) and
 * PLUS (or OK) on it opens an edit session (sub-state of MENU: mode, IP, mask, gateway, DNS1, DNS2,
 * Apply; nothing is saved before Apply); DHCP is chosen there with the mode page.
 * Design: docs/selector-bridge-design.md section 7c.
 */

#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_app_desc.h"
#include "device_info.h"
#include "selector_wire.h"
#include "wifi_manager.h"
#include "ethernet_manager.h"
#include "preset_server.h"
#include "selector_keys.h"
#include "selector_macro.h"
#include "eth_netcfg.h"
#include "ip_editor.h"
#include "selector_tr_menu.h"

#define TAG "SEL_MENU"

#define CENTRAL_SILENCE_MS 3000  // without a valid central frame, the menu comes back
// Confirm / enter: PLUS (4-key selector) or the center OK key (5-key selector)
#define MENU_CONFIRM_KEYS (SELECTOR_KEY_PLUS | SELECTOR_KEY_OK)
#define CENTRAL_KEY_IDLE_MS 3000 // with no key pressed on the real selector (CENTRAL only); a held key restarts it, same
#define POPUP_RESET_WAIT_MS 5000 // reset procedure: how long to wait for the central's start screen
#define NET_POLL_MS 500          // how often the network state is re-read in the menu
#define ENTRY_POLL_MS 100        // how often the availability reason of a macro entry is re-read
#define TEXT_LEN 40              // scratch size for formatting before truncating to 16 columns
#define STORE_RETRY_TICKS 100    // a recorded macro that could not be stored is retried this many ticks (about 1 s)
#define RUN_COPY_RETRY_TICKS 100 // the macro of a /iniciar run that could not be copied is retried this many ticks (about 1 s)
#define MACRO_RESULT_SHOW_MS 5000 // how long the result page (MACRO OK / MACRO FAIL) shows, or until a key
#define NET_EDIT_IDLE_MS 30000   // the Ethernet edit session is cancelled after this long without a key
#define NET_MSG_MS 2000          // how long SAVED / FAILED / BUSY shows on the Ethernet IP page

// Menu pages: the project page, the four entries, then the IP and MAC pages
#define PAGE_PROJECT 0
#define PAGE_ENTER 1
#define PAGE_RECORD 2
#define PAGE_REPLAY 3
#define PAGE_TEST 4
#define PAGE_IFACE_FIRST 5

// Sub-pages of the Ethernet network edit session
typedef enum {
    NET_SUB_MODE = 0,
    NET_SUB_IP,
    NET_SUB_MASK,
    NET_SUB_GW,
    NET_SUB_DNS1,
    NET_SUB_DNS2,
    NET_SUB_APPLY
} net_sub_t;

typedef enum {
    MENU_STATE_MENU = 0,
    MENU_STATE_CENTRAL,
    MENU_STATE_REPLAY,
    MENU_STATE_STATUS
} menu_state_t;

// Who started the replay: the menu entry [REPLAY MACRO], or a POST /iniciar run (reports to /status)
typedef enum {
    REPLAY_OWNER_NONE = 0,
    REPLAY_OWNER_MENU,
    REPLAY_OWNER_RUN
} replay_owner_t;

// Which central screen is taken as the pop-up while the gate is closed and none is stored.
// Confirmed on the bench (open questions F2).
typedef enum {
    CAPTURE_NONE = 0,
    CAPTURE_FIRST, // the first screen after the central goes from absent to present (incl. boot)
    CAPTURE_DIFF   // the first screen that differs from the last one before the gate closed
} capture_t;

static struct
{
    menu_state_t state;
    bool started; // the first tick has run (gate closed, reset procedure begun)
    int page;
    bool central_present;     // a valid central frame arrived within CENTRAL_SILENCE_MS (any state)
    uint32_t last_central_ms; // last valid central frame, drives presence and the exit rules
    uint32_t last_key_ms; // last time a key was pressed or changed on the real selector (a held key keeps it current), for the key idle exit
    uint32_t last_net_ms;
    uint8_t user_keys;     // keys currently pressed on the real selector
    uint8_t handback_mask; // keys held when the central took over: masked until released
    selector_keys_t keys;
    bool dirty;            // the screen must be emitted again
    char last_l1[SELECTOR_LCD_COLS + 1];
    char last_l2[SELECTOR_LCD_COLS + 1];

    // Ethernet network edit session (nothing is saved until Apply) and the short result text
    // shown on the Ethernet IP page
    struct
    {
        bool active;
        net_sub_t sub;
        eth_netcfg_t cfg; // working copy, host byte order
        ip_editor_t ed;   // editor of the current address field
        bool blink;       // the cursor digit shows as _ on this redraw
        uint32_t last_key_ms;
    } net;
    bool msg_active;
    char msg[SELECTOR_LCD_COLS + 1];
    uint32_t msg_ms;
    // Short refusal text of the [START TEST] entry (BUSY / NO TEST), shown on its page for NET_MSG_MS
    bool test_msg_active;
    char test_msg[SELECTOR_LCD_COLS + 1];
    uint32_t test_msg_ms;

    // Pop-up store and reset procedure
    char popup[SELECTOR_MACRO_POPUP_MAX]; // the central's start screen, normalized
    bool popup_valid;
    bool popup_ready;      // the central is showing its start screen again (its menus are reset)
    bool reset_active;     // the reset wait is running
    uint32_t reset_start_ms;
    char last_norm[SELECTOR_MACRO_POPUP_MAX]; // the last central screen, normalized
    char ref_norm[SELECTOR_MACRO_POPUP_MAX];  // the last central screen before the gate closed
    capture_t capture;

    // Macro recording and the cached answer of the scratchpad query
    bool recording;
    bool store_pending; // the recorded macro is in s_rec_buf and still has to be stored
    int store_tries;
    bool macro_cached; // last good answer of preset_server_macro_query()
    bool claim_held;   // the selector claim of preset_server is held (see claim_service())

    // Macro replay and the result of a /iniciar run
    replay_owner_t replay_owner;
    bool run_pending;    // a /iniciar run waits for the central to be ready, then starts the replay
    int run_copy_tries;
    bool report_pending; // the result of the run is not yet handed to preset_server
    preset_macro_result_t report_result;
    bool result_active;  // the result page shows on page 0
    bool result_test;    // ... of a jig test started from [START TEST] (else of a macro replay)
    char result_reason[SELECTOR_LCD_COLS + 1]; // failure text of that test, uppercase, cut to the display
    bool test_pending;   // a jig test started from [START TEST] has not reported its result yet
    bool result_ok;
    preset_macro_result_t result_cause;
    uint32_t result_ms;
    uint8_t replay_mask;   // key mask the next reply is expected to carry
    bool replay_done;      // the last reply of the script went out; the message of the same event ends the replay
    bool run_active;       // last good answer of preset_server_run_active_try()
} s_menu = {.state = MENU_STATE_MENU, .dirty = true, .capture = CAPTURE_NONE};

static uint8_t s_rec_buf[SELECTOR_MACRO_MAX];
static size_t s_rec_len;
static selector_macro_enc_t s_enc;
static selector_macro_iter_t s_iter;

// POST /iniciar to the bridge task: the request flag (set by the HTTP task, consumed in the tick) and
// a mirror of "the first tick has run" so a request is refused when the bridge never started.
static atomic_bool s_run_req;
static volatile bool s_started_pub;

static void menu_set_state(menu_state_t st)
{
    s_menu.state = st;
}

// The claim stays held while the menu is transparent and while a recorded macro waits to be stored,
// so /iniciar cannot start a run that the late store would overwrite. The release is bounded (5 ms)
// and retried on later ticks; the claim is kept until it succeeds.
static void claim_service(void)
{
    if (s_menu.claim_held && s_menu.state == MENU_STATE_MENU && !s_menu.store_pending) {
        if (preset_server_selector_release()) {
            s_menu.claim_held = false; // /iniciar is accepted again
        }
    }
}

// ─── Output helpers ─────────────────────────────────────────────────────────

static void emit_screen(const char *l1, const char *l2)
{
    selector_msg_t m;
    memset(&m, 0, sizeof(m));
    m.type = SELECTOR_MSG_SCREEN;
    memset(m.u.screen.row, ' ', sizeof(m.u.screen.row));
    size_t n1 = strnlen(l1, SELECTOR_LCD_COLS);
    size_t n2 = strnlen(l2, SELECTOR_LCD_COLS);
    memcpy(m.u.screen.row[0], l1, n1);
    memcpy(m.u.screen.row[1], l2, n2);
    selector_bridge_emit(SELECTOR_DIR_DOWNSTREAM, &m);
}

static void emit_keys(uint8_t pressed)
{
    selector_msg_t m;
    memset(&m, 0, sizeof(m));
    m.type = SELECTOR_MSG_KEYS;
    m.u.keys.pressed = pressed;
    selector_bridge_emit(SELECTOR_DIR_UPSTREAM, &m);
}

// ─── Pages ──────────────────────────────────────────────────────────────────

static int page_count(void)
{
    return PAGE_IFACE_FIRST + (wifi_is_enabled() ? 2 : 0) + (ethernet_is_enabled() ? 2 : 0);
}

// Ethernet IP page (-1 when Ethernet is disabled); PLUS (or OK) on it opens the network edit session
static int page_eth_ip(void)
{
    return ethernet_is_enabled() ? PAGE_IFACE_FIRST + (wifi_is_enabled() ? 2 : 0) : -1;
}

static bool is_entry_page(int page)
{
    return page >= PAGE_ENTER && page < PAGE_IFACE_FIRST;
}

// A valid macro is in the scratchpad. The query never blocks for long; on a lock timeout the last
// good answer is kept and asked again on the next poll.
static bool macro_in_scratchpad(void)
{
    bool present;
    if (preset_server_macro_query(&present)) {
        s_menu.macro_cached = present;
    }
    return s_menu.macro_cached;
}

// A run or a replay is going on, or its result is still on the way to /status
static bool menu_busy(void)
{
    bool active;
    if (preset_server_run_active_try(&active)) // bounded lock: this runs in the bridge task
    {
        s_menu.run_active = active;
    }
    return s_menu.run_active || s_menu.state == MENU_STATE_REPLAY || s_menu.run_pending ||
        s_menu.report_pending;
}

// Why a menu entry cannot be used now, or NULL when it can. First match wins.
static const char *entry_reason(int page)
{
    if (page == PAGE_ENTER) {
        if (menu_busy()) {
            return "BUSY";
        }
        return s_menu.central_present ? NULL : "NO CENTRAL";
    }
    if (menu_busy() || s_menu.store_pending) {
        return "BUSY";
    }
    if (page == PAGE_TEST) {
        // Only the pop-up has to be known (a /iniciar jig run needs no more); the model check is in the start
        return s_menu.popup_valid ? NULL : "NO CENTRAL";
    }
    if (page == PAGE_REPLAY && !macro_in_scratchpad()) {
        return "NO MACRO";
    }
    if (!s_menu.popup_valid) {
        return "NO CENTRAL";
    }
    if (!s_menu.popup_ready) {
        return "WAIT CENTRAL";
    }
    return NULL;
}

static void copy_cols(char *dst, const char *src)
{
    memset(dst, 0, SELECTOR_LCD_COLS + 1);
    strncpy(dst, src, SELECTOR_LCD_COLS);
}

static void render_project(char *l1, char *l2)
{
    const esp_app_desc_t *app = esp_app_get_description();
    char name[TEXT_LEN];
    char ver[TEXT_LEN];
    char suffix[8];
    char line2[TEXT_LEN];

    // Uppercase, like every string the selector shows
    size_t i = 0;
    for (; i < sizeof(name) - 1 && app->project_name[i] != '\0'; i++) {
        name[i] = (char)toupper((unsigned char)app->project_name[i]);
    }
    name[i] = '\0';

    snprintf(suffix, sizeof(suffix), " HW%d", HW_VERSION);
    if (isdigit((unsigned char)app->version[0])) {
        snprintf(ver, sizeof(ver), "V%s", app->version);
    } else {
        snprintf(ver, sizeof(ver), "%s", app->version);
    }

    // Keep the hardware suffix when the version is too long
    size_t keep = SELECTOR_LCD_COLS - strlen(suffix);
    if (strlen(ver) > keep) {
        ver[keep] = '\0';
    }
    size_t ver_len = strlen(ver); // at most SELECTOR_LCD_COLS - strlen(suffix)
    memcpy(line2, ver, ver_len);
    memcpy(line2 + ver_len, suffix, strlen(suffix) + 1);

    copy_cols(l1, name);
    copy_cols(l2, line2);
}

static void format_ip(esp_netif_t *netif, char *out, size_t len)
{
    esp_netif_ip_info_t info;
    if (netif != NULL && esp_netif_get_ip_info(netif, &info) == ESP_OK) {
        snprintf(out, len, IPSTR, IP2STR(&info.ip));
    } else {
        snprintf(out, len, "0.0.0.0");
    }
}

// 17 characters with colons do not fit in 16 columns: 12 hex digits
static void format_mac(const uint8_t *mac, char *out, size_t len)
{
    snprintf(out, len, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

// kind 0 = IP, 1 = MAC. The MAC comes from the chip, so it is right even when the
// interface is down or its netif does not exist.
static void render_iface(bool wifi, int kind, char *l1, char *l2)
{
    char label[TEXT_LEN];
    char value[TEXT_LEN];
    uint8_t mac[6] = {0};

    snprintf(label, sizeof(label), "%s %s", wifi ? "WIFI" : "ETH", kind == 0 ? "IP" : "MAC");
    if (!wifi && kind == 0) {
        snprintf(label, sizeof(label), "ETH IP %s", eth_netcfg_tag_text(ethernet_get_tag()));
    }
    if (kind == 0) {
        format_ip(wifi ? wifi_get_netif() : ethernet_get_netif(), value, sizeof(value));
    } else {
        if (wifi) {
            esp_read_mac(mac, ESP_MAC_WIFI_STA);
        } else {
            ethernet_get_mac(mac);
        }
        format_mac(mac, value, sizeof(value));
    }
    copy_cols(l1, label);
    copy_cols(l2, value);
}

// lwIP address (network byte order, as stored by esp_netif) to host order
static uint32_t ip_to_host(uint32_t addr)
{
    return ((addr & 0xFFu) << 24) | ((addr & 0xFF00u) << 8) | ((addr >> 8) & 0xFF00u) | (addr >> 24);
}

static uint32_t *net_field(net_sub_t sub)
{
    eth_netcfg_t *c = &s_menu.net.cfg;
    switch (sub) {
    case NET_SUB_IP:
        return &c->ip;
    case NET_SUB_GW:
        return &c->gw;
    case NET_SUB_DNS1:
        return &c->dns1;
    case NET_SUB_DNS2:
        return &c->dns2;
    default:
        return NULL;
    }
}

static void render_net(char *l1, char *l2)
{
    const eth_netcfg_t *c = &s_menu.net.cfg;
    char a[TEXT_LEN];
    char v[16];

    switch (s_menu.net.sub) {
    case NET_SUB_MODE:
        copy_cols(l1, "ETH MODE");
        copy_cols(l2, c->mode == ETH_NETCFG_STATIC ? "STATIC" : "DHCP");
        break;
    case NET_SUB_MASK:
        eth_netcfg_format(c->mask, v);
        snprintf(a, sizeof(a), "ETH MASK /%d", eth_netcfg_prefix(c->mask));
        copy_cols(l1, a);
        copy_cols(l2, v);
        break;
    case NET_SUB_APPLY: {
        eth_netcfg_err_t err = eth_netcfg_validate(c);
        snprintf(a, sizeof(a), "APPLY%s",
                 (err == ETH_NETCFG_OK && c->mode == ETH_NETCFG_STATIC && ethernet_overlaps_wifi(c)) ? " !WIFI" : "");
        copy_cols(l1, a);
        copy_cols(l2, err != ETH_NETCFG_OK ? eth_netcfg_err_short(err) : "PLUS=OK MINUS=NO");
        break;
    }
    default: {
        const char *label = s_menu.net.sub == NET_SUB_IP ? "ETH IP"
            : s_menu.net.sub == NET_SUB_GW               ? "ETH GATEWAY"
            : s_menu.net.sub == NET_SUB_DNS1             ? "ETH DNS1"
                                                         : "ETH DNS2";
        bool none = s_menu.net.sub != NET_SUB_IP && ip_editor_get(&s_menu.net.ed) == 0;

        snprintf(a, sizeof(a), "%s%s", label, none ? " NONE" : "");
        ip_editor_format(&s_menu.net.ed, v);
        if (s_menu.net.blink) {
            v[ip_editor_digit_col(&s_menu.net.ed)] = '_';
        }
        copy_cols(l1, a);
        copy_cols(l2, v);
        break;
    }
    }
}

static void render_page(int page, char *l1, char *l2)
{
    if (s_menu.net.active) {
        render_net(l1, l2);
        return;
    }
    if (page == PAGE_PROJECT) {
        if (s_menu.result_active && s_menu.result_test) {
            copy_cols(l1, s_menu.result_ok ? "TEST OK" : "TEST FAIL");
            copy_cols(l2, s_menu.result_ok ? "JIG PASSED" : s_menu.result_reason);
            return;
        }
        if (s_menu.result_active) {
            const char *cause = s_menu.result_cause == PRESET_MACRO_SILENT ? "CENTRAL SILENT" : "PROTOCOL ERROR";

            copy_cols(l1, s_menu.result_ok ? "MACRO OK" : "MACRO FAIL");
            copy_cols(l2, s_menu.result_ok ? "REPLAY DONE" : cause);
            return;
        }
        render_project(l1, l2);
        return;
    }
    if (page >= PAGE_ENTER && page < PAGE_IFACE_FIRST) {
        const char *reason = entry_reason(page);
        const char *title = page == PAGE_ENTER ? "[ENTER CENTRAL]"
            : page == PAGE_RECORD              ? "[RECORD MACRO]"
            : page == PAGE_TEST                ? "[START TEST]"
                                               : "[REPLAY MACRO]";
        copy_cols(l1, title);
        copy_cols(l2, reason != NULL ? reason : "PLUS = GO");
        if (page == PAGE_TEST && s_menu.test_msg_active &&
            (uint32_t)(selector_bridge_now_ms() - s_menu.test_msg_ms) < NET_MSG_MS) {
            copy_cols(l2, s_menu.test_msg); // the start was refused
        }
        return;
    }

    int p = page - PAGE_IFACE_FIRST;
    if (wifi_is_enabled()) {
        if (p < 2) {
            render_iface(true, p, l1, l2);
            return;
        }
        p -= 2;
    }
    if (ethernet_is_enabled() && p < 2) {
        render_iface(false, p, l1, l2);
        if (p == 0 && s_menu.msg_active && (uint32_t)(selector_bridge_now_ms() - s_menu.msg_ms) < NET_MSG_MS) {
            copy_cols(l2, s_menu.msg); // SAVED / FAILED / BUSY after an Apply or a refused PLUS
        }
        return;
    }
    render_project(l1, l2);
}

// Emits the current page when it changed (or when forced)
static void menu_show(bool force)
{
    char l1[SELECTOR_LCD_COLS + 1];
    char l2[SELECTOR_LCD_COLS + 1];

    render_page(s_menu.page, l1, l2);
    if (force || strcmp(l1, s_menu.last_l1) != 0 || strcmp(l2, s_menu.last_l2) != 0) {
        memcpy(s_menu.last_l1, l1, sizeof(l1));
        memcpy(s_menu.last_l2, l2, sizeof(l2));
        emit_screen(l1, l2);
    }
}

// ─── Pop-up store and reset procedure ───────────────────────────────────────

static void popup_clear(void)
{
    s_menu.popup[0] = '\0';
    s_menu.popup_valid = false;
    s_menu.popup_ready = false;
}

// Copy of the stored pop-up for other tasks (selector_tr_menu_popup()), refreshed every tick
static portMUX_TYPE s_popup_mux = portMUX_INITIALIZER_UNLOCKED;
static char s_popup_pub[SELECTOR_MACRO_POPUP_MAX];
static bool s_popup_pub_valid;

static void popup_publish(void)
{
    portENTER_CRITICAL(&s_popup_mux);
    s_popup_pub_valid = s_menu.popup_valid;
    if (s_menu.popup_valid) {
        memcpy(s_popup_pub, s_menu.popup, sizeof(s_popup_pub));
    }
    portEXIT_CRITICAL(&s_popup_mux);
}

bool selector_tr_menu_popup(char *out, size_t cap)
{
    bool valid;
    if (out == NULL || cap == 0) {
        return false;
    }
    portENTER_CRITICAL(&s_popup_mux);
    valid = s_popup_pub_valid;
    if (valid) {
        strncpy(out, s_popup_pub, cap - 1);
        out[cap - 1] = '\0';
    }
    portEXIT_CRITICAL(&s_popup_mux);
    return valid;
}

// Called for every screen the central sends, in every state
static void popup_track(const selector_screen_t *screen)
{
    char norm[SELECTOR_MACRO_POPUP_MAX];
    size_t n = selector_macro_normalize_popup(screen->row, norm, sizeof(norm));

    // Only while the gate is closed: the central then shows its start screen
    if (s_menu.state == MENU_STATE_MENU && n > 0) {
        if (s_menu.popup_valid) {
            if (strcmp(norm, s_menu.popup) == 0 && !s_menu.popup_ready) {
                s_menu.popup_ready = true;
                s_menu.reset_active = false;
                ESP_LOGI(TAG, "Central is back on its start screen");
            }
        } else if (s_menu.capture == CAPTURE_FIRST ||
                   (s_menu.capture == CAPTURE_DIFF && strcmp(norm, s_menu.ref_norm) != 0)) {
            memcpy(s_menu.popup, norm, sizeof(s_menu.popup));
            s_menu.popup_valid = true;
            s_menu.popup_ready = true; // a start screen that was just captured is by definition reset
            s_menu.reset_active = false;
            s_menu.capture = CAPTURE_NONE;
            ESP_LOGI(TAG, "Pop-up stored: %s", s_menu.popup);
        }
    }
    memcpy(s_menu.last_norm, norm, sizeof(s_menu.last_norm));
}

// Bench (open questions F1): the bench central shows its start screen again after about 1 s without
// communication, other models certainly within 5 s, so POPUP_RESET_WAIT_MS stays.
static void reset_begin(uint32_t now_ms)
{
    s_menu.popup_ready = false;
    s_menu.reset_active = true;
    s_menu.reset_start_ms = now_ms;
}

// ─── State changes ──────────────────────────────────────────────────────────

// Stores the recorded macro. Invalid content is dropped; a lock timeout keeps it pending.
static void store_try(void)
{
    if (selector_macro_validate(s_rec_buf, s_rec_len) != SELECTOR_MACRO_OK) {
        ESP_LOGW(TAG, "Recorded macro is not valid (%u bytes): dropped", (unsigned)s_rec_len);
        s_menu.store_pending = false;
    } else if (preset_server_macro_store(s_rec_buf, s_rec_len)) {
        ESP_LOGI(TAG, "Macro stored in the scratchpad (%u bytes)", (unsigned)s_rec_len);
        s_menu.store_pending = false;
        s_menu.macro_cached = true;
    } else if (++s_menu.store_tries >= STORE_RETRY_TICKS) {
        ESP_LOGE(TAG, "recorded macro could not be stored");
        s_menu.store_pending = false;
    }
}

static void recording_finish(void)
{
    s_menu.recording = false;
    s_rec_len = selector_macro_enc_finish(&s_enc);
    s_menu.store_pending = true;
    s_menu.store_tries = 0;
    store_try();
}

static void enter_menu(uint32_t now_ms)
{
    ESP_LOGI(TAG, "Showing the Prog menu");
    if (s_menu.recording) {
        recording_finish();
    }
    menu_set_state(MENU_STATE_MENU);
    s_menu.page = 0;
    s_menu.dirty = true;
    selector_bridge_set_reply_gate(false);
    emit_keys(0); // the central's cached key state must be idle while it is silent

    // Reset procedure: the central must show its start screen again (rule on capture: see
    // capture_t, unverified)
    memcpy(s_menu.ref_norm, s_menu.last_norm, sizeof(s_menu.ref_norm));
    s_menu.capture = CAPTURE_DIFF;
    reset_begin(now_ms);
}

// Ends a replay (success or failure) and returns to the menu with the reset procedure. The result
// is fixed here, before the reset: a later reset timeout does not change it.
static void replay_end(preset_macro_result_t res, uint32_t now_ms)
{
    replay_owner_t owner = s_menu.replay_owner;

    ESP_LOGI(TAG, "Replay ended: result %d", (int)res);
    selector_bridge_set_drop_events(false);
    s_menu.replay_done = false;
    enter_menu(now_ms);
    s_menu.replay_owner = REPLAY_OWNER_NONE;
    s_menu.result_active = true;
    s_menu.result_test = false;
    s_menu.result_ok = (res == PRESET_MACRO_OK);
    s_menu.result_cause = res;
    s_menu.result_ms = now_ms;
    s_menu.dirty = true;
    if (owner == REPLAY_OWNER_RUN) {
        s_menu.report_pending = true;
        s_menu.report_result = res;
    }
}

// Starts the replay of the macro in s_rec_buf. The first key mask is set before the gate opens, so
// the first reply already carries it (the port applies keys right before each reply). Returns
// false when the macro has no header (nothing started).
static bool replay_begin(uint32_t now_ms, replay_owner_t owner)
{
    uint8_t mask;

    if (!selector_macro_iter_init(&s_iter, s_rec_buf, s_rec_len)) {
        return false;
    }
    ESP_LOGI(TAG, "Replay started (%u bytes)", (unsigned)s_rec_len);
    menu_set_state(MENU_STATE_REPLAY);
    s_menu.replay_owner = owner;
    s_menu.last_central_ms = now_ms;
    s_menu.result_active = false;
    s_menu.dirty = true;
    if (!selector_macro_iter_next(&s_iter, &mask)) {
        replay_end(PRESET_MACRO_OK, now_ms); // no replies in the script: nothing to send
        return true;
    }
    s_menu.replay_mask = mask;
    s_menu.replay_done = false;
    emit_keys(mask);
    selector_bridge_set_drop_events(true); // before the gate opens: noise from before the replay never counts
    selector_bridge_set_reply_gate(true);
    return true;
}

// The /iniciar run ends without a replay (never left the menu): no result page, no reset
static void run_fail(preset_macro_result_t res)
{
    s_menu.run_pending = false;
    s_menu.report_pending = true;
    s_menu.report_result = res;
}

// Starts the replay of a pending /iniciar run once the central shows its start screen. The wait for
// the reset is the one already running (POPUP_RESET_WAIT_MS), so it is the remaining part of it.
static void run_service(uint32_t now_ms)
{
    if (!s_menu.run_pending) {
        return;
    }
    if (s_menu.state != MENU_STATE_MENU) {
        run_fail(PRESET_MACRO_UNAVAILABLE);
    } else if (s_menu.popup_ready) {
        if (s_menu.store_pending) {
            return; // not expected under the claim; wait for the store
        }
        size_t len = 0;
        if (preset_server_macro_copy(s_rec_buf, sizeof(s_rec_buf), &len)) {
            s_rec_len = len;
            s_menu.run_pending = false;
            if (!replay_begin(now_ms, REPLAY_OWNER_RUN)) {
                run_fail(PRESET_MACRO_UNAVAILABLE);
            }
        } else if (++s_menu.run_copy_tries >= RUN_COPY_RETRY_TICKS) {
            ESP_LOGE(TAG, "macro of the run could not be copied");
            run_fail(PRESET_MACRO_UNAVAILABLE);
        }
    } else if (!s_menu.reset_active) {
        ESP_LOGW(TAG, "Run: central not ready");
        run_fail(PRESET_MACRO_NOT_READY);
    }
    // else: the reset wait is running, keep waiting
}

// Hands the result of a /iniciar run to preset_server (bounded lock, retried on later ticks)
static void report_service(void)
{
    if (s_menu.report_pending && preset_server_macro_run_finish(s_menu.report_result)) {
        s_menu.report_pending = false;
    }
}

// A jig test started from [START TEST] has ended: show its result on page 0. Bounded locks, retried on
// later ticks.
static void test_service(uint32_t now_ms)
{
    bool active;
    bool pass;
    char reason[48];

    if (!s_menu.test_pending || s_menu.state != MENU_STATE_MENU || !preset_server_run_active_try(&active) || active ||
        !preset_server_jig_result(&pass, reason, sizeof(reason))) {
        return;
    }
    s_menu.test_pending = false;
    s_menu.result_test = true;
    s_menu.result_ok = pass;
    memset(s_menu.result_reason, 0, sizeof(s_menu.result_reason));
    for (size_t i = 0; i < SELECTOR_LCD_COLS && reason[i] != '\0'; i++) {
        s_menu.result_reason[i] = (char)toupper((unsigned char)reason[i]);
    }
    if (!pass && s_menu.result_reason[0] == '\0') {
        snprintf(s_menu.result_reason, sizeof(s_menu.result_reason), "UNKNOWN");
    }
    s_menu.result_active = true;
    s_menu.result_ms = now_ms;
    s_menu.page = 0;
    s_menu.dirty = true;
    ESP_LOGI(TAG, "Jig test ended: %s", pass ? "PASS" : "FAIL");
}

bool selector_tr_menu_run_macro(void)
{
    if (!s_started_pub) {
        return false;
    }
    atomic_store(&s_run_req, true);
    return true;
}

static void enter_central(uint32_t now_ms)
{
    ESP_LOGI(TAG, "Central transparent: gate open");
    menu_set_state(MENU_STATE_CENTRAL);
    s_menu.handback_mask = s_menu.user_keys; // keys held now stay released until let go
    s_menu.last_central_ms = now_ms;
    s_menu.last_key_ms = now_ms;
    s_menu.reset_active = false; // the next arrival in MENU starts a new reset
    selector_bridge_set_reply_gate(true);
}

// â”€â”€â”€ Ethernet network session â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

static void net_msg(const char *text, uint32_t now_ms)
{
    copy_cols(s_menu.msg, text);
    s_menu.msg_ms = now_ms;
    s_menu.msg_active = true;
    s_menu.dirty = true;
}

static void net_cancel(void)
{
    s_menu.net.active = false;
    s_menu.net.blink = false;
    s_menu.dirty = true;
}

static void net_start(uint32_t now_ms)
{
    memset(&s_menu.net, 0, sizeof(s_menu.net));
    ethernet_get_config(&s_menu.net.cfg);
    s_menu.net.active = true;
    s_menu.net.sub = NET_SUB_MODE;
    s_menu.net.last_key_ms = now_ms;
    s_menu.msg_active = false;
    s_menu.dirty = true;
}

// Moves to a sub-page; the editor of an address field starts on its first (or last) digit
static void net_goto(net_sub_t sub, bool last_digit)
{
    uint32_t *f = net_field(sub);

    s_menu.net.sub = sub;
    s_menu.net.blink = false;
    if (f != NULL) {
        ip_editor_set(&s_menu.net.ed, *f);
        while (last_digit && ip_editor_next(&s_menu.net.ed)) {
        }
    }
}

// DHCP mode has only the Mode and Apply pages
static net_sub_t net_sub_next(void)
{
    net_sub_t s = s_menu.net.sub;
    if (s_menu.net.cfg.mode != ETH_NETCFG_STATIC) {
        return s == NET_SUB_MODE ? NET_SUB_APPLY : s;
    }
    return s < NET_SUB_APPLY ? (net_sub_t)(s + 1) : s;
}

static net_sub_t net_sub_prev(void)
{
    net_sub_t s = s_menu.net.sub;
    if (s_menu.net.cfg.mode != ETH_NETCFG_STATIC) {
        return s == NET_SUB_APPLY ? NET_SUB_MODE : s;
    }
    return s > NET_SUB_MODE ? (net_sub_t)(s - 1) : s;
}

static void net_apply(uint32_t now_ms)
{
    const char *text;

    if (menu_busy()) // a run may have started since the session began
    {
        text = "BUSY";
    } else if (eth_netcfg_validate(&s_menu.net.cfg) != ETH_NETCFG_OK) {
        return; // blocked: the Apply page shows why
    } else {
        text = ethernet_set_config(&s_menu.net.cfg, 0, NULL) == ETH_SET_OK ? "SAVED" : "FAILED";
    }
    net_cancel();
    net_msg(text, now_ms);
}

static void net_keys(uint8_t edges, uint32_t now_ms)
{
    eth_netcfg_t *c = &s_menu.net.cfg;
    net_sub_t sub = s_menu.net.sub;
    uint32_t *f = net_field(sub);

    s_menu.net.last_key_ms = now_ms;
    if (edges == 0) {
        return;
    }
    s_menu.net.blink = false;
    if (menu_busy()) {
        net_cancel();
    } else if ((edges & SELECTOR_KEY_OK) && sub != NET_SUB_APPLY) {
        net_goto(net_sub_next(), false); // OK accepts the value (already in the working copy) and moves on
    } else if (sub == NET_SUB_MODE) {
        if (edges & (SELECTOR_KEY_PLUS | SELECTOR_KEY_MINUS)) {
            c->mode = c->mode == ETH_NETCFG_STATIC ? ETH_NETCFG_DHCP : ETH_NETCFG_STATIC;
            if (c->mode == ETH_NETCFG_STATIC && c->mask == 0) {
                esp_netif_ip_info_t info;
                uint32_t ip = 0;
                uint32_t mask = 0;
                esp_netif_t *netif = ethernet_get_netif();

                if (netif != NULL && esp_netif_get_ip_info(netif, &info) == ESP_OK) {
                    ip = ip_to_host(info.ip.addr);
                    mask = ip_to_host(info.netmask.addr);
                }
                eth_netcfg_defaults_for_static(c, ip, mask);
                c->mode = ETH_NETCFG_STATIC;
            }
        } else if (edges & SELECTOR_KEY_RIGHT) {
            net_goto(net_sub_next(), false);
        } else if (edges & SELECTOR_KEY_LEFT) {
            net_cancel(); // leaves without saving
        }
    } else if (f != NULL) {
        if (edges & SELECTOR_KEY_PLUS) {
            ip_editor_up(&s_menu.net.ed);
            *f = ip_editor_get(&s_menu.net.ed);
        } else if (edges & SELECTOR_KEY_MINUS) {
            ip_editor_down(&s_menu.net.ed);
            *f = ip_editor_get(&s_menu.net.ed);
        } else if (edges & SELECTOR_KEY_RIGHT) {
            if (!ip_editor_next(&s_menu.net.ed)) {
                net_goto(net_sub_next(), false);
            }
        } else if (edges & SELECTOR_KEY_LEFT) {
            if (!ip_editor_prev(&s_menu.net.ed)) {
                net_goto(net_sub_prev(), true);
            }
        }
    } else if (sub == NET_SUB_MASK) {
        int p = eth_netcfg_prefix(c->mask);
        if (edges & (SELECTOR_KEY_PLUS | SELECTOR_KEY_MINUS)) {
            if (p < 8 || p > 30) {
                p = 24;
            }
            p += (edges & SELECTOR_KEY_PLUS) ? 1 : -1;
            p = p > 30 ? 8 : p < 8 ? 30
                                   : p;
            c->mask = eth_netcfg_mask_from_prefix(p);
        } else if (edges & SELECTOR_KEY_RIGHT) {
            net_goto(net_sub_next(), false);
        } else if (edges & SELECTOR_KEY_LEFT) {
            net_goto(net_sub_prev(), true);
        }
    } else // NET_SUB_APPLY
    {
        if (edges & MENU_CONFIRM_KEYS) {
            net_apply(now_ms);
        } else if (edges & SELECTOR_KEY_MINUS) {
            net_cancel();
        } else if (edges & SELECTOR_KEY_LEFT) {
            net_goto(net_sub_prev(), true);
        }
    }
    menu_show(true);
}

// PLUS or OK on a menu entry
static void menu_pick(uint32_t now_ms)
{
    if (s_menu.page == page_eth_ip()) {
        if (menu_busy()) // a run or replay is going on
        {
            net_msg("BUSY", now_ms);
        } else {
            net_start(now_ms);
        }
        return;
    }
    switch (s_menu.page) {
    case PAGE_ENTER:
        // The claim is atomic with the start of a run: it fails while a run is active
        if (entry_reason(PAGE_ENTER) != NULL) {
            break; // no central (or busy): the page shows why
        }
        if (s_menu.claim_held || preset_server_selector_claim()) {
            s_menu.claim_held = true;
            enter_central(now_ms);
        }
        break;
    case PAGE_RECORD:
        if (entry_reason(PAGE_RECORD) == NULL) {
            if (!selector_macro_enc_begin(&s_enc, s_rec_buf, sizeof(s_rec_buf), s_menu.popup)) {
                ESP_LOGW(TAG, "Recording not started: the header does not fit");
                break;
            }
            if (!s_menu.claim_held && !preset_server_selector_claim()) {
                break; // a run started meanwhile: stay in the menu
            }
            s_menu.claim_held = true;
            s_menu.recording = true;
            ESP_LOGI(TAG, "Recording started");
            enter_central(now_ms);
        }
        break;
    case PAGE_REPLAY:
        if (entry_reason(PAGE_REPLAY) == NULL) {
            size_t len = 0;
            if (!preset_server_macro_copy(s_rec_buf, sizeof(s_rec_buf), &len)) {
                break; // lock timeout or the macro is gone: stay in the menu
            }
            if (!s_menu.claim_held && !preset_server_selector_claim()) {
                break; // a run started meanwhile: stay in the menu
            }
            s_menu.claim_held = true; // kept until the first tick back in the menu: /iniciar answers 409 meanwhile
            s_rec_len = len;
            if (!replay_begin(now_ms, REPLAY_OWNER_MENU)) {
                ESP_LOGW(TAG, "Replay not started: the macro has no header");
            }
        }
        break;
    case PAGE_TEST:
        if (entry_reason(PAGE_TEST) == NULL) {
            const char *refused = preset_server_menu_test_start();
            if (refused != NULL) {
                copy_cols(s_menu.test_msg, refused);
                s_menu.test_msg_ms = now_ms;
                s_menu.test_msg_active = true;
                s_menu.dirty = true;
            }
            // On success the run is active: the page shows BUSY until it ends, then the result page
            // (also on /status)
            s_menu.test_pending = refused == NULL;
        }
        break;
    default:
        break;
    }
}

// ─── Translator callbacks ───────────────────────────────────────────────────

static void on_user_keys(uint8_t pressed)
{
    uint32_t now = selector_bridge_now_ms();
    bool changed = pressed != s_menu.user_keys;
    uint8_t edges = selector_keys_update(&s_menu.keys, pressed, NULL);
    s_menu.user_keys = pressed;

    switch (s_menu.state) {
    case MENU_STATE_MENU: {
        int count = page_count();
        if (s_menu.net.active) {
            net_keys(edges, now);
            break;
        }
        if (s_menu.result_active && edges != 0) {
            s_menu.result_active = false; // this key press only dismisses the result page
            s_menu.dirty = true;
        } else if (edges & SELECTOR_KEY_RIGHT) {
            s_menu.page = (s_menu.page + 1) % count;
            menu_show(true);
        } else if (edges & SELECTOR_KEY_LEFT) {
            s_menu.page = (s_menu.page + count - 1) % count;
            menu_show(true);
        } else if (edges & MENU_CONFIRM_KEYS) {
            menu_pick(now);
        }
        break;
    }
    case MENU_STATE_CENTRAL:
        if (changed) {
            s_menu.last_key_ms = now;
        }
        s_menu.handback_mask &= pressed;
        emit_keys((uint8_t)(pressed & ~s_menu.handback_mask & ~SELECTOR_KEY_OK)); // the central does not know OK
        break;
    case MENU_STATE_REPLAY: // the real selector's keys are ignored during a replay
    case MENU_STATE_STATUS:
    default:
        break;
    }
}

static void menu_on_msg(void *ctx, selector_dir_t dir, const selector_msg_t *msg)
{
    (void)ctx;

    if (dir == SELECTOR_DIR_UPSTREAM) {
        if (msg->type == SELECTOR_MSG_KEYS) {
            on_user_keys(msg->u.keys.pressed);
        }
        return;
    }

    uint32_t now = selector_bridge_now_ms();
    s_menu.last_central_ms = now;
    if (!s_menu.central_present) {
        // Absent to present (also at boot): the first screen from now on is the pop-up
        s_menu.central_present = true;
        s_menu.capture = CAPTURE_FIRST;
        ESP_LOGI(TAG, "Central present");
    }
    if (msg->type == SELECTOR_MSG_SCREEN) {
        popup_track(&msg->u.screen);
    }

    switch (s_menu.state) {
    case MENU_STATE_MENU:
        // The Prog menu owns the screen and the buzzer. The backlight still follows the central,
        // because it is not repeated and would be lost when the central is entered.
        if (msg->type == SELECTOR_MSG_BACKLIGHT) {
            selector_bridge_emit(SELECTOR_DIR_DOWNSTREAM, msg);
        }
        break;
    case MENU_STATE_STATUS:
        // A valid frame from the central means it is master again
        enter_central(now);
        selector_bridge_emit(SELECTOR_DIR_DOWNSTREAM, msg);
        break;
    case MENU_STATE_REPLAY:
        selector_bridge_emit(SELECTOR_DIR_DOWNSTREAM, msg);
        if (s_menu.replay_done) {
            // The message that came with the last reply is out (screen, beep) and the popup tracking
            // has seen it: now the replay ends
            replay_end(PRESET_MACRO_OK, now);
        }
        break;
    case MENU_STATE_CENTRAL:
    default:
        selector_bridge_emit(SELECTOR_DIR_DOWNSTREAM, msg);
        break;
    }
}

// A reply went to the central. While recording, every reply feeds the encoder with the key mask
// that was actually sent (the key that picked the entry is masked by handback_mask, so it is not
// recorded). While replaying, reply k sets the key mask of reply k+1; when the script has no more
// replies, the replay succeeded.
static void menu_on_reply(void *ctx, uint8_t keys)
{
    (void)ctx;
    if (s_menu.recording && !selector_macro_enc_reply(&s_enc, keys)) {
        ESP_LOGW(TAG, "Recording buffer full: recording ends");
        enter_menu(selector_bridge_now_ms());
    } else if (s_menu.state == MENU_STATE_REPLAY && !s_menu.replay_done) {
        uint8_t mask;
        if (keys != s_menu.replay_mask) {
            // A mask went missing (queue full) or arrived late: the central did not see the macro
            // as recorded, so the run must not report success
            ESP_LOGW(TAG, "Replay failed: reply carried keys 0x%02X, expected 0x%02X", (unsigned)keys,
                     (unsigned)s_menu.replay_mask);
            replay_end(PRESET_MACRO_PROTOCOL, selector_bridge_now_ms());
        } else if (selector_macro_iter_next(&s_iter, &mask)) {
            s_menu.replay_mask = mask;
            emit_keys(mask);
        } else {
            // The script is done: no more replies go out. The message of this same event follows
            // at once (menu_on_msg), is forwarded, and ends the replay.
            s_menu.replay_done = true;
            selector_bridge_set_reply_gate(false);
        }
    }
}

// The central sent a corrupt frame (framing, checksum, length, cut off): a replay fails. Frames
// that are well formed but not for the Prog (other id, unknown function) never get here.
static void menu_on_drop(void *ctx, selector_side_t side, selector_drop_reason_t reason)
{
    (void)ctx;
    if (s_menu.state == MENU_STATE_REPLAY && !s_menu.replay_done && side == SELECTOR_SIDE_CENTRAL) {
        ESP_LOGW(TAG, "Replay failed: corrupt frame from the central (reason %d)", (int)reason);
        replay_end(PRESET_MACRO_PROTOCOL, selector_bridge_now_ms());
    }
}

static void menu_on_link(void *ctx, selector_side_t side, bool up)
{
    (void)ctx;
    // The selector may have been reset or replugged: draw the menu again
    if (side == SELECTOR_SIDE_SELECTOR && up) {
        s_menu.dirty = true;
    }
    // Central side: the panel link is a session (open gate), not presence. Presence and the stored
    // pop-up are handled in menu_on_msg and menu_on_tick, so nothing to do here.
}

static void menu_on_mode(void *ctx, bool central_slave)
{
    (void)ctx;
    if (central_slave) {
        // TODO(master mode): a replay running here would be abandoned without replay_end(), leaving
        // a /iniciar run at status 1. Finish it first when master mode exists (never sent today).
        if (s_menu.recording) {
            recording_finish(); // unreachable until master mode exists
        }
        menu_set_state(MENU_STATE_STATUS);
        emit_screen("PROGRAMMING...", "");
        emit_keys(0);
    } else if (s_menu.state == MENU_STATE_STATUS) {
        // Back to the central: the exit rules apply if it does not talk again
        enter_central(selector_bridge_now_ms());
    }
}

static void menu_on_tick(void *ctx, uint32_t now_ms)
{
    (void)ctx;

    if (s_menu.store_pending) {
        store_try();
    }
    claim_service();
    if (atomic_exchange(&s_run_req, false)) {
        s_menu.run_pending = true;
        s_menu.run_copy_tries = 0;
    }
    report_service();
    test_service(now_ms);
    popup_publish();

    if (!s_menu.started) {
        // Boot: the menu shows and the gate closes, the reset procedure waits for the pop-up.
        // (The gate is open from the port start until this first tick, a few milliseconds.)
        s_menu.started = true;
        s_started_pub = true;
        selector_bridge_set_reply_gate(false);
        reset_begin(now_ms);
    }

    // Presence, in every state: lost after CENTRAL_SILENCE_MS without a valid central frame.
    // Only a loss (or the reset timeout) clears the stored pop-up.
    if (s_menu.central_present && (uint32_t)(now_ms - s_menu.last_central_ms) >= CENTRAL_SILENCE_MS) {
        ESP_LOGI(TAG, "Central lost: pop-up cleared");
        s_menu.central_present = false;
        s_menu.reset_active = false;
        s_menu.capture = CAPTURE_NONE;
        popup_clear();
    }

    // A key that is held keeps the key idle timer restarting until it is released.
    if (s_menu.state == MENU_STATE_CENTRAL && s_menu.user_keys != 0) {
        s_menu.last_key_ms = now_ms;
    }
    // Exit rules. Both values confirmed on the bench (open questions D2, F8): 3 s of central silence,
    // 3 s with no key pressed (also while recording).
    if (s_menu.state == MENU_STATE_REPLAY && (uint32_t)(now_ms - s_menu.last_central_ms) >= CENTRAL_SILENCE_MS) {
        replay_end(PRESET_MACRO_SILENT, now_ms); // the only time-based failure of a replay
    } else if (s_menu.state == MENU_STATE_CENTRAL &&
               (uint32_t)(now_ms - s_menu.last_central_ms) >= CENTRAL_SILENCE_MS) {
        enter_menu(now_ms);
    } else if (s_menu.state == MENU_STATE_CENTRAL && (uint32_t)(now_ms - s_menu.last_key_ms) >= CENTRAL_KEY_IDLE_MS) {
        enter_menu(now_ms);
    }

    if (s_menu.state == MENU_STATE_MENU) {
        if (s_menu.reset_active && (uint32_t)(now_ms - s_menu.reset_start_ms) >= POPUP_RESET_WAIT_MS) {
            // The central did not show its start screen in time
            ESP_LOGW(TAG, "Reset wait timed out: pop-up cleared");
            s_menu.reset_active = false;
            s_menu.capture = CAPTURE_NONE; // a failed capture must not stay armed
            popup_clear();
        }
        if (s_menu.result_active && (uint32_t)(now_ms - s_menu.result_ms) >= MACRO_RESULT_SHOW_MS) {
            s_menu.result_active = false;
            s_menu.dirty = true;
        }
    }
    run_service(now_ms); // outside the guard: a run that finds the menu gone fails instead of waiting

    // The Ethernet edit session ends on idle, when a run or replay starts, or when MENU is left
    if (s_menu.net.active &&
        (s_menu.state != MENU_STATE_MENU || menu_busy() ||
         (uint32_t)(now_ms - s_menu.net.last_key_ms) >= NET_EDIT_IDLE_MS)) {
        net_cancel();
    }

    if (s_menu.state == MENU_STATE_MENU) {
        bool entry_page = is_entry_page(s_menu.page) && !s_menu.net.active;
        uint32_t poll_ms = entry_page ? ENTRY_POLL_MS : NET_POLL_MS;
        if (s_menu.dirty) {
            s_menu.dirty = false;
            s_menu.last_net_ms = now_ms;
            menu_show(true);
        } else if ((uint32_t)(now_ms - s_menu.last_net_ms) >= poll_ms) {
            s_menu.last_net_ms = now_ms;
            if (s_menu.net.active) {
                s_menu.net.blink = !s_menu.net.blink; // the cursor digit alternates with _
            }
            menu_show(false);
        }
    }
}

static const selector_translator_t s_menu_translator = {
    .ctx = NULL,
    .on_msg = menu_on_msg,
    .on_link = menu_on_link,
    .on_mode = menu_on_mode,
    .on_tick = menu_on_tick,
    .on_reply = menu_on_reply, // recording and replay
    .gate_closed_at_start = true, // the menu keeps the central silent from the first frame
    .on_drop = menu_on_drop,      // replay: corrupt frames from the central
};

const selector_translator_t *selector_tr_menu(void)
{
    return &s_menu_translator;
}