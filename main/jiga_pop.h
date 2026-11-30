/*
 * jiga_pop: table driven step sequencer of the Pop family jig tests
 * (docs/jiga-familia-pop-legero.md). Pure C, no ESP-IDF dependency.
 *
 * A test is a jiga_pop_def_t (cycle table, final table, cycle count, CMD2 of
 * the safe stop). Legero is the only one defined today.
 *
 * The caller owns the UART and the clock. It sends the request in the output
 * on every response (lockstep) or on retransmit, feeds every accepted response
 * to jiga_pop_on_response(), and calls jiga_pop_poll() often. A step ends
 * when its hold time has elapsed and at least one response arrived after the
 * step started. Responses that were already in flight when the step began may
 * be counted for it; the caller should drop stale bytes on a step change.
 *
 * On every exit (pass, fail, abort, timeout) the output carries the safe-stop
 * sequence (CMD1 = 2, then CMD1 = 11, both with the test's CMD2) that the
 * caller must send.
 */

#ifndef JIGA_POP_H
#define JIGA_POP_H

#include <stdbool.h>
#include <stdint.h>

#include "jiga_run.h"
#include "jiga_wire.h"

#define JIGA_POP_RESP_TIMEOUT_MS 1000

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

typedef struct
{
    const char *name;
    const jiga_step_t *cycle;
    unsigned cycle_count;
    const jiga_step_t *final;
    unsigned final_count;
    uint8_t cycles;
    uint8_t stop_cmd2; /* CMD2 of the two safe-stop requests */
} jiga_pop_def_t;

typedef struct
{
    const jiga_pop_def_t *def;
    jiga_run_t state;
    jiga_fail_t reason;
    uint32_t resp_timeout_ms; /* overridable after init, defaults from the defines */
    uint32_t total_limit_ms; /* computed from the tables in init, overridable */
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
} jiga_pop_t;

/* Definition of a test, NULL when the test is not a Pop test. */
const jiga_pop_def_t *jiga_pop_def_for(jiga_test_t test);

void jiga_pop_init(jiga_pop_t *t, const jiga_pop_def_t *def);
void jiga_pop_start(jiga_pop_t *t, uint32_t now_ms);
void jiga_pop_on_response(jiga_pop_t *t, const jiga_response_t *r, uint32_t now_ms);
void jiga_pop_poll(jiga_pop_t *t, uint32_t now_ms, jiga_out_t *out);
void jiga_pop_abort(jiga_pop_t *t, uint32_t now_ms, jiga_out_t *out);

#endif /* JIGA_POP_H */
