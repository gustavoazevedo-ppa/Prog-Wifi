/*
 * jiga_legero: step sequencer of the Pop / Legero jig test
 * (docs/jiga-familia-pop-legero.md). Pure C, no ESP-IDF dependency.
 *
 * The caller owns the UART and the clock. It sends the command in the output
 * on every response (lockstep) or on retransmit, feeds every accepted response
 * to jiga_legero_on_response(), and calls jiga_legero_poll() often. A step
 * ends when its hold time has elapsed and at least one response arrived after
 * the step started. Responses that were already in flight when the step began
 * may be counted for it; the caller should drop stale bytes on a step change.
 *
 * On every exit (pass, fail, abort, timeout) the output carries the safe-stop
 * sequence (CMD1 = 2, then CMD1 = 11, CMD2 = 1) that the caller must send.
 */

#ifndef JIGA_LEGERO_H
#define JIGA_LEGERO_H

#include <stdbool.h>
#include <stdint.h>

#include "jiga_wire.h"

/* Real duration of the jig's wait unit "U". The original firmware counts main
 * loop turns (~15 per U), so the real value is not known. CALIBRATE ON THE
 * BENCH: one cycle is ~4150 U. */
#ifndef JIGA_LEGERO_MS_PER_U
#define JIGA_LEGERO_MS_PER_U 1
#endif

#define JIGA_LEGERO_CYCLES 3
#define JIGA_LEGERO_U_PER_CYCLE 4150
#define JIGA_LEGERO_RESP_TIMEOUT_MS 1000
#define JIGA_LEGERO_TOTAL_LIMIT_MS \
    (JIGA_LEGERO_CYCLES * JIGA_LEGERO_U_PER_CYCLE * JIGA_LEGERO_MS_PER_U + 10000)

typedef enum
{
    JIGA_CHK_NONE = 0,
    JIGA_CHK_ENC_B, /* store the encoder as reference B */
    JIGA_CHK_ENC_A, /* store the encoder as A */
    JIGA_CHK_ENC_CMP, /* fail when A equals B */
    JIGA_CHK_OK /* response must carry 'O' 'K' */
} jiga_check_t;

typedef struct
{
    uint8_t cmd1;
    uint8_t cmd2;
    uint16_t hold_u;
    jiga_check_t check;
} jiga_step_t;

typedef enum
{
    JIGA_RUN_RUNNING = 0,
    JIGA_RUN_PASS,
    JIGA_RUN_FAIL
} jiga_run_t;

typedef enum
{
    JIGA_FAIL_NONE = 0,
    JIGA_FAIL_ENC_STUCK, /* encoder A equals B */
    JIGA_FAIL_NO_RESPONSE,
    JIGA_FAIL_CONFIG_NOT_OK,
    JIGA_FAIL_TOTAL_TIMEOUT,
    JIGA_FAIL_ABORTED
} jiga_fail_t;

typedef struct
{
    jiga_run_t state;
    jiga_fail_t reason;
    uint8_t cmd1; /* command to send while RUNNING */
    uint8_t cmd2;
    uint8_t cmd3;
    uint8_t stop_len; /* 2 when the run ended, else 0 */
    uint8_t stop_cmd1[2]; /* safe-stop sequence, sent in order */
    uint8_t stop_cmd2;
    uint8_t cycle; /* 0-based cycle in progress */
    uint8_t enc_a;
    uint8_t enc_b;
} jiga_legero_out_t;

typedef struct
{
    jiga_run_t state;
    jiga_fail_t reason;
    uint32_t resp_timeout_ms; /* overridable, defaults from the defines */
    uint32_t total_limit_ms;
    uint32_t t_start;
    uint32_t t_step;
    uint32_t t_rx;
    uint8_t cycle;
    uint8_t index; /* index in the cycle table, or in the final table */
    bool in_final;
    bool rx_in_step;
    bool last_ok;
    uint8_t last_enc;
    uint8_t enc_a;
    uint8_t enc_b;
} jiga_legero_t;

void jiga_legero_init(jiga_legero_t *t);
void jiga_legero_start(jiga_legero_t *t, uint32_t now_ms);
void jiga_legero_on_response(jiga_legero_t *t, const jiga_response_t *r, uint32_t now_ms);
void jiga_legero_poll(jiga_legero_t *t, uint32_t now_ms, jiga_legero_out_t *out);
void jiga_legero_abort(jiga_legero_t *t, uint32_t now_ms, jiga_legero_out_t *out);

/* Step tables, exposed for tests and documentation. */
extern const jiga_step_t jiga_legero_cycle_steps[];
extern const unsigned jiga_legero_cycle_step_count;
extern const jiga_step_t jiga_legero_final_steps[];
extern const unsigned jiga_legero_final_step_count;

const char *jiga_legero_fail_str(jiga_fail_t reason);

#endif /* JIGA_LEGERO_H */
