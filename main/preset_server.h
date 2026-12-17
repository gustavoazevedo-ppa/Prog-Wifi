#ifndef PRESET_SERVER_H
#define PRESET_SERVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_http_server.h"

/**
 * Local HTTP API used by the Stinger (see docs/preset-api-spec.md):
 *   POST /iniciar  - fetch the preset (preset.conf) and start the tests
 *   GET  /status   - state of the current run
 *
 * The server listens on port 80 on all interfaces (Wi-Fi and Ethernet).
 * Test actions are only logged for now (UART protocol is not implemented yet).
 * Both endpoints require the X-API-Key header (constant in preset_server.c).
 *
 * Call once after the network stack is initialised (esp_netif_init()).
 */
void preset_server_start(void);

/* True once the HTTP server is up (used to gate the OTA rollback validation). */
bool preset_server_running(void);

/* True while a test run is in progress (admin actions are refused meanwhile). */
bool preset_server_run_active(void);

/* Validate "Authorization: Basic" against the console credentials
 * (CONSOLE_AUTH_USER / CONSOLE_AUTH_PASS in preset_server.c). */
bool preset_server_basic_auth_ok(httpd_req_t *req);

/* ─── Run history and last preset (read by the admin API) ─────────────────── */

#define PRESET_HISTORY_LEN 20  /* requests kept (RAM only, since boot) */
#define PRESET_SOURCE_MAX 448  /* size of the preset source URL buffer */
#define PRESET_BIN_MAX 2048    /* max decoded preset size (bytes) */
#define PRESET_MAX_HEX_CHARS 6144 /* max preset / macro file size (download and upload): 2 KB binary = 4096 hex chars, plus slack */

typedef enum {
    PRESET_HRES_RUNNING = 0, /* accepted, reply not decided yet */
    PRESET_HRES_OK,          /* 200: preset found and run started */
    PRESET_HRES_ERROR,       /* accepted but failed (404 / 500) */
    PRESET_HRES_REJECTED,    /* never started (400 / 401 / 409) */
} preset_hist_result_t;

typedef enum {
    PRESET_LVL_NA = 0,   /* not applicable / unknown */
    PRESET_LVL_CUSTOMER, /* {caminho}/{cliente}/preset.conf */
    PRESET_LVL_STATE,    /* {caminho}/{estado}/preset.conf */
    PRESET_LVL_DEFAULT,  /* {caminho}/preset.conf */
    PRESET_LVL_NONE,     /* every location returned 404 */
} preset_level_t;

typedef struct
{
    uint32_t seq;        /* 1, 2, 3 ... since boot (every request, also rejected ones) */
    uint32_t start_s;    /* uptime (s) when the request arrived */
    preset_hist_result_t result;
    uint16_t code;       /* HTTP status sent, 0 while running */
    preset_level_t level;
    uint16_t bytes;      /* decoded preset size, 0 if none */
    bool has_crc;
    uint32_t crc32;      /* CRC-32 of the decoded preset */
    uint32_t duration_ms;
    char id[24];         /* "" if the request had no usable id */
    char product[24];
    char cliente[16];
    char estado[8];
} preset_history_entry_t;

/* Copies up to max entries, newest first. Returns how many. */
size_t preset_server_history_snapshot(preset_history_entry_t *out, size_t max);

/* Details of the last preset that was downloaded and decoded successfully. */
typedef struct
{
    uint32_t seq;        /* history sequence number of the run that loaded it */
    char id[24];
    char source[PRESET_SOURCE_MAX]; /* URL it came from */
    preset_level_t level;
    uint16_t bytes;
    uint32_t crc32;
    uint32_t loaded_s;   /* uptime (s) when it was loaded */
} preset_info_t;

/* Consistent copy of the last preset (metadata + bytes). Returns false if there is none
 * yet (since boot) or bin_cap is too small. */
bool preset_server_preset_snapshot(preset_info_t *info, uint8_t *bin, size_t bin_cap, size_t *bin_len);

/* ─── Macro scratchpad access for the selector bridge task ─────────────────
 * The scratchpad holds either a binary preset or a macro (ASCII, first byte '#').
 * These take the data lock with a PRESET_MACRO_LOCK_MS timeout so the bridge task is never
 * blocked for long; false from a lock timeout means "try again later". */
#define PRESET_MACRO_LOCK_MS 5

/* Selector claim: taken by the Prog menu when it goes transparent (CENTRAL / recording), released
 * when it is back in the menu and a recorded macro is no longer pending. Atomic with the start of
 * a run: claim fails (false) while a run is active or on a lock timeout; POST /iniciar answers 409
 * while the claim is held. Both use the 5 ms timeout; release returns false on a timeout and the
 * caller keeps the claim and retries. (The admin-busy check stays with the caller.) */
bool preset_server_selector_claim(void);
bool preset_server_selector_release(void);

/* *present = the scratchpad holds a valid macro. False = lock timeout (*present untouched). */
bool preset_server_macro_query(bool *present);

/* Copies the macro out. True only if the scratchpad holds a valid macro that fits cap. */
bool preset_server_macro_copy(uint8_t *out, size_t cap, size_t *len);

/* Validates, then stores a recorded macro (source "recorded"). False = invalid or lock timeout. */
bool preset_server_macro_store(const uint8_t *data, size_t len);

/* Stores the text of a preset or macro file (as received, up to the download limit of
 * 6144 bytes) in the scratchpad, source "upload". Same rules as the /iniciar download: "//"
 * comments are removed, a macro or a hex preset is told apart and validated, and nothing is
 * written on failure. text is modified in place. For the admin API upload. */
typedef enum {
    PRESET_UPLOAD_OK = 0,
    PRESET_UPLOAD_BUSY,      /* a test run is active, or the selector is in use */
    PRESET_UPLOAD_BAD_MACRO,
    PRESET_UPLOAD_BAD_HEX,
    PRESET_UPLOAD_NO_MEM,
} preset_upload_result_t;
preset_upload_result_t preset_server_upload(char *text, size_t len, bool *is_macro, int *nbytes, uint32_t *crc);
/* Result of a macro replay started by POST /iniciar (reported by the menu translator). */
typedef enum {
    PRESET_MACRO_OK = 0,
    PRESET_MACRO_NOT_READY,   /* central not back on its start screen in time */
    PRESET_MACRO_SILENT,      /* central stopped talking during the replay */
    PRESET_MACRO_PROTOCOL,    /* framing / checksum / length error during the replay */
    PRESET_MACRO_UNAVAILABLE, /* selector bridge not running, or the macro could not be read */
} preset_macro_result_t;

/* Menu entry [START TEST]: starts the same jig run as POST /iniciar with an empty caminho (model and
 * test from the central's pop-up). Called from the bridge task, never blocks for long. Returns NULL
 * when the run started (status 1 on /status, id 0), else a short text for the 16 column display:
 * "BUSY" (a run, the selector claim or an admin action is active, or a lock timeout) or "NO TEST"
 * (refused: no pop-up, unknown model, no test; the reason is on /status as status 3). */
const char *preset_server_menu_test_start(void);

/* Outcome of the last jig run (set before the run stops being active): *pass, and the failure text
 * in reason (empty on a pass). False = lock timeout (5 ms), call again. */
bool preset_server_jig_result(bool *pass, char *reason, size_t cap);

/* Like preset_server_run_active() but for the bridge task: the lock is taken with a
 * PRESET_MACRO_LOCK_MS timeout. False = lock timeout (*active untouched), keep the last answer. */
bool preset_server_run_active_try(bool *active);

/* Ends the running run: status 2 for OK, 3 plus one short message otherwise. Does nothing when
 * no run is running. False = lock timeout (5 ms), call again; true = handled. */
bool preset_server_macro_run_finish(preset_macro_result_t r);

#endif // PRESET_SERVER_H
