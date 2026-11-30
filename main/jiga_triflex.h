/*
 * jiga_triflex: table driven step sequencer of the Triflex family jig tests
 * (docs/jiga-familia-full-range.md, docs/jiga-state-machine.md section 3).
 * Pure C, no ESP-IDF dependency.
 *
 * A test is a jiga_triflex_def_t (request id 'C' or 'L', one table of rows).
 * Full Range is the only one selectable today; the set 20 table (Connect,
 * Facility) exists but is not returned by jiga_triflex_def_for() yet.
 *
 * Flow: a ready phase (CmdJiga 0 until JIGA_TRIFLEX_READY_MS after the first
 * response, no motor bit before that), then cycles of rows. A row is sent from
 * the moment the previous one ended and ends when its hold elapsed, a response
 * arrived in the row and its guard window (if any) holds on the encoder of the
 * latest response. The caller owns the UART and the clock, sends the request in
 * the output on every response (lockstep) or on retransmit, feeds every
 * accepted response to jiga_triflex_on_response() and calls
 * jiga_triflex_poll() often.
 *
 * On every exit (pass, fail, abort, timeout) the output carries the safe stop:
 * one request with CmdJiga 0.
 */

#ifndef JIGA_TRIFLEX_H
#define JIGA_TRIFLEX_H

#include <stdbool.h>
#include <stdint.h>

#include "jiga_run.h"
#include "jiga_wire.h"

#define JIGA_TRIFLEX_RESP_TIMEOUT_MS 1000
#define JIGA_TRIFLEX_READY_MS 2000
#define JIGA_TRIFLEX_HOLD_U 254 /* every row, scaled by JIGA_MS_PER_U */
#define JIGA_TRIFLEX_ENC_STALL_MS 5000
/* TODO(J11): placeholder, the original waits forever for a window. Calibrate on the bench. */
#ifndef JIGA_TRIFLEX_WINDOW_TIMEOUT_MS
#define JIGA_TRIFLEX_WINDOW_TIMEOUT_MS 10000
#endif

typedef enum
{
    JIGA_GUARD_NONE = 0,
    JIGA_GUARD_START, /* marks the side seen */
    JIGA_GUARD_STOP, /* needs the side marked */
    JIGA_GUARD_RETURN, /* needs the side marked */
    JIGA_GUARD_END, /* either side */
    JIGA_GUARD_COUNT
} jiga_guard_t;

typedef struct
{
    uint8_t cmd; /* CmdJiga */
    bool moving; /* the motor is commanded: the encoder must change (watchdog) */
    jiga_guard_t guard; /* window the encoder must be in to end the row */
} jiga_tf_step_t;

typedef struct
{
    uint8_t id; /* 'C' or 'L' */
    const char *name;
    const jiga_tf_step_t *steps;
    unsigned count;
    uint8_t cycles;
} jiga_triflex_def_t;

typedef struct
{
    const jiga_triflex_def_t *def;
    jiga_run_t state;
    jiga_fail_t reason;
    uint32_t resp_timeout_ms; /* overridable after init */
    uint32_t total_limit_ms; /* computed in init, overridable */
    uint32_t ready_ms; /* overridable after init */
    uint32_t t_start;
    uint32_t t_ready; /* time of the first response */
    uint32_t t_step;
    uint32_t t_rx;
    uint32_t t_enc; /* last encoder change, reset at every row start */
    uint16_t last_enc;
    uint16_t enc_ref;
    uint8_t cycle;
    uint8_t index;
    bool ready_seen;
    bool in_ready;
    bool rx_in_step;
    bool seen_a;
    bool seen_b;
} jiga_triflex_t;

/* Definition of a test, NULL when the test is not a selectable Triflex test. */
const jiga_triflex_def_t *jiga_triflex_def_for(jiga_test_t test);

void jiga_triflex_init(jiga_triflex_t *t, const jiga_triflex_def_t *def);
void jiga_triflex_start(jiga_triflex_t *t, uint32_t now_ms);
void jiga_triflex_on_response(jiga_triflex_t *t, const jiga_response_t *r, uint32_t now_ms);
void jiga_triflex_poll(jiga_triflex_t *t, uint32_t now_ms, jiga_out_t *out);
void jiga_triflex_abort(jiga_triflex_t *t, uint32_t now_ms, jiga_out_t *out);

#endif /* JIGA_TRIFLEX_H */
