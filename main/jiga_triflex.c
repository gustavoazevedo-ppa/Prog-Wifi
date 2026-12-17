/* jiga_triflex: table driven Triflex family jig test sequencer (pure C, see jiga_triflex.h). */

#include "jiga_triflex.h"

#include <string.h>

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#define TRIFLEX_CYCLES 3
#define CMD_STOP 0x00
#define CMD_FWR JIGA_TRIFLEX_CMD_FWR
#define CMD_REV JIGA_TRIFLEX_CMD_REV
#define CMD_HIGHSP JIGA_TRIFLEX_CMD_HIGHSP

/* Rows of set 10 (Full Range). */
static const jiga_tf_step_t s_set10[] = {
    // clang-format off
    { CMD_FWR,                true,  JIGA_GUARD_START  },
    { CMD_FWR | CMD_HIGHSP,   true,  JIGA_GUARD_STOP   },
    { CMD_STOP,               false, JIGA_GUARD_NONE   },
    { CMD_REV,                true,  JIGA_GUARD_RETURN },
    { CMD_REV | CMD_HIGHSP,   true,  JIGA_GUARD_END    },
    { CMD_REV,                true,  JIGA_GUARD_NONE   },
    { CMD_STOP,               false, JIGA_GUARD_NONE   },
    // clang-format on
};

/*
 * Rows of set 20 (Connect, Facility, Facility Axis). The sets mirror each
 * other, so the HIGHsp bit is the reverse direction here. The original watchdog
 * does not count it as motor, the Prog does.
 *
 * Connect uses this set with id 'C' (J12). The original picks the set by the
 * banner and, on its probe path, uses set 10; its comment says the Connect then
 * stops answering when HIGHsp turns on. The Prog selects by pop-up, so the
 * banner path applies. Bench unverified. Facility and Facility Axis use it with id 'L' (J13).
 */
static const jiga_tf_step_t s_set20[] = {
    // clang-format off
    { CMD_FWR,                true,  JIGA_GUARD_START  },
    { CMD_FWR | CMD_REV,      true,  JIGA_GUARD_STOP   },
    { CMD_STOP,               false, JIGA_GUARD_NONE   },
    { CMD_HIGHSP,             true,  JIGA_GUARD_RETURN },
    { CMD_HIGHSP | CMD_REV,   true,  JIGA_GUARD_END    },
    { CMD_STOP,               false, JIGA_GUARD_NONE   },
    { CMD_STOP,               false, JIGA_GUARD_NONE   },
    // clang-format on
};

static const jiga_triflex_def_t s_full_range_def = {
    JIGA_TRIFLEX_ID_CONNECT,
    "full_range",
    s_set10,
    ARRAY_LEN(s_set10),
    TRIFLEX_CYCLES,
};

static const jiga_triflex_def_t s_connect_def = {
    JIGA_TRIFLEX_ID_CONNECT,
    "connect",
    s_set20,
    ARRAY_LEN(s_set20),
    TRIFLEX_CYCLES,
};

static const jiga_triflex_def_t s_facility_def = {
    JIGA_TRIFLEX_ID_FACILITY,
    "facility",
    s_set20,
    ARRAY_LEN(s_set20),
    TRIFLEX_CYCLES,
};

/* One row per test. A test with enabled = false has its table but cannot be selected yet. */
typedef struct
{
    jiga_test_t test;
    const jiga_triflex_def_t *def;
    bool enabled;
} test_row_t;

static const test_row_t s_tests[] = {
    // clang-format off
    { JIGA_TEST_FULL_RANGE, &s_full_range_def, true  },
    { JIGA_TEST_CONNECT,    &s_connect_def,    true  },
    { JIGA_TEST_FACILITY,   &s_facility_def,   true  },
    // clang-format on
};

/*
 * Position windows, strict bounds, 16 bit encoder. Side A counts up from about
 * 0, side B counts down from 65535. One line per window, indexed by guard.
 * The upper bounds are wider than 16 bits where the original's are (never reached).
 */
typedef struct
{
    uint32_t a_lo;
    uint32_t a_hi;
    uint32_t b_lo;
    uint32_t b_hi;
} window_t;

static const window_t s_windows[JIGA_GUARD_COUNT] = {
    // clang-format off
    [JIGA_GUARD_START]  = {  50, 150, 65450, 65500 },
    [JIGA_GUARD_STOP]   = { 700, 900, 64650, 64800 },
    [JIGA_GUARD_RETURN] = { 500, 600, 64900, 65000 },
    [JIGA_GUARD_END]    = {  10, 100, 65400, 65550 },
    // clang-format on
};

const jiga_triflex_def_t *jiga_triflex_def_for(jiga_test_t test)
{
    for (size_t i = 0; i < ARRAY_LEN(s_tests); i++) {
        if (s_tests[i].test == test) {
            return s_tests[i].enabled ? s_tests[i].def : NULL;
        }
    }
    return NULL;
}

static uint32_t total_limit_for(const jiga_triflex_def_t *def)
{
    uint32_t guard_rows = 0;

    for (unsigned i = 0; i < def->count; i++) {
        if (def->steps[i].guard != JIGA_GUARD_NONE) {
            guard_rows++;
        }
    }
    return (uint32_t)def->count * JIGA_TRIFLEX_HOLD_U * def->cycles * JIGA_MS_PER_U + JIGA_TRIFLEX_READY_MS +
        def->cycles * guard_rows * JIGA_TRIFLEX_WINDOW_TIMEOUT_MS + JIGA_TOTAL_MARGIN_MS;
}

static void finish(jiga_triflex_t *t, jiga_run_t state, jiga_fail_t reason)
{
    t->state = state;
    t->reason = reason;
}

static void begin_row(jiga_triflex_t *t, uint32_t now_ms)
{
    t->t_step = now_ms;
    t->t_enc = now_ms;
    t->enc_ref = t->last_enc;
    t->rx_in_step = false;
}

void jiga_triflex_init(jiga_triflex_t *t, const jiga_triflex_def_t *def)
{
    memset(t, 0, sizeof(*t));
    t->def = def;
    t->resp_timeout_ms = JIGA_TRIFLEX_RESP_TIMEOUT_MS;
    t->ready_ms = JIGA_TRIFLEX_READY_MS;
    t->total_limit_ms = total_limit_for(def);
    t->in_ready = true;
}

void jiga_triflex_start(jiga_triflex_t *t, uint32_t now_ms)
{
    uint32_t resp_timeout = t->resp_timeout_ms;
    uint32_t total_limit = t->total_limit_ms;
    uint32_t ready = t->ready_ms;

    jiga_triflex_init(t, t->def);
    t->resp_timeout_ms = resp_timeout ? resp_timeout : JIGA_TRIFLEX_RESP_TIMEOUT_MS;
    t->total_limit_ms = total_limit ? total_limit : total_limit_for(t->def);
    t->ready_ms = ready;
    t->t_start = now_ms;
    t->t_rx = now_ms;
}

void jiga_triflex_on_response(jiga_triflex_t *t, const jiga_response_t *r, uint32_t now_ms)
{
    if (t->state != JIGA_RUN_RUNNING || r == NULL || r->family != JIGA_FAMILY_TRIFLEX) {
        return;
    }
    t->t_rx = now_ms;
    t->rx_in_step = true;
    t->last_enc = jiga_wire_triflex_encoder(r);
    if (t->last_enc != t->enc_ref) {
        t->enc_ref = t->last_enc;
        t->t_enc = now_ms;
    }
    if (!t->ready_seen) {
        t->ready_seen = true;
        t->t_ready = now_ms;
    }
}

static bool in_window(uint32_t v, uint32_t lo, uint32_t hi)
{
    return v > lo && v < hi;
}

/* Evaluates the guard on the latest encoder value, updating the side marks. */
static bool guard_ok(jiga_triflex_t *t, jiga_guard_t guard)
{
    const window_t *w;
    bool a;
    bool b;

    if (guard == JIGA_GUARD_NONE || guard >= JIGA_GUARD_COUNT) {
        return true;
    }
    w = &s_windows[guard];
    a = in_window(t->last_enc, w->a_lo, w->a_hi);
    b = in_window(t->last_enc, w->b_lo, w->b_hi);
    switch (guard) {
    case JIGA_GUARD_START:
        t->seen_a = t->seen_a || a;
        t->seen_b = t->seen_b || b;
        return a || b;
    case JIGA_GUARD_STOP:
    case JIGA_GUARD_RETURN:
        return (t->seen_a && a) || (t->seen_b && b);
    case JIGA_GUARD_END:
    default:
        return a || b;
    }
}

static void advance(jiga_triflex_t *t, uint32_t now_ms)
{
    t->index++;
    if (t->index >= t->def->count) {
        t->index = 0;
        t->cycle++;
        t->seen_a = false; /* side marks are cleared every cycle (the original never clears them) */
        t->seen_b = false;
        if (t->cycle >= t->def->cycles) {
            finish(t, JIGA_RUN_PASS, JIGA_FAIL_NONE);
            return;
        }
    }
    begin_row(t, now_ms);
}

static void run_row(jiga_triflex_t *t, uint32_t now_ms)
{
    const jiga_tf_step_t *s = &t->def->steps[t->index];
    uint32_t hold_ms = (uint32_t)JIGA_TRIFLEX_HOLD_U * JIGA_MS_PER_U;
    uint32_t elapsed = now_ms - t->t_step;

    if (s->moving && (uint32_t)(now_ms - t->t_enc) >= JIGA_TRIFLEX_ENC_STALL_MS) {
        finish(t, JIGA_RUN_FAIL, JIGA_FAIL_ENC_NO_PULSE);
        return;
    }
    if (elapsed < hold_ms || !t->rx_in_step) {
        return;
    }
    if (!guard_ok(t, s->guard)) {
        if (elapsed - hold_ms >= JIGA_TRIFLEX_WINDOW_TIMEOUT_MS) {
            finish(t, JIGA_RUN_FAIL, JIGA_FAIL_WINDOW_TIMEOUT);
        }
        return;
    }
    advance(t, now_ms);
}

static void fill_out(const jiga_triflex_t *t, jiga_out_t *out)
{
    memset(out, 0, sizeof(*out));
    out->state = t->state;
    out->reason = t->reason;
    out->family = JIGA_FAMILY_TRIFLEX;
    out->cycle = t->cycle;
    out->req.id = t->def->id;
    if (t->state == JIGA_RUN_RUNNING) {
        out->req.cmd1 = t->in_ready ? CMD_STOP : t->def->steps[t->index].cmd;
    } else {
        out->stop_len = 1;
        out->stop[0].id = t->def->id;
        out->stop[0].cmd1 = CMD_STOP;
    }
}

void jiga_triflex_poll(jiga_triflex_t *t, uint32_t now_ms, jiga_out_t *out)
{
    if (t->state == JIGA_RUN_RUNNING) {
        if ((uint32_t)(now_ms - t->t_start) >= t->total_limit_ms) {
            finish(t, JIGA_RUN_FAIL, JIGA_FAIL_TOTAL_TIMEOUT);
        } else if ((uint32_t)(now_ms - t->t_rx) >= t->resp_timeout_ms) {
            finish(t, JIGA_RUN_FAIL, JIGA_FAIL_NO_RESPONSE);
        } else if (t->in_ready) {
            if (t->ready_seen && (uint32_t)(now_ms - t->t_ready) >= t->ready_ms) {
                t->in_ready = false;
                begin_row(t, now_ms);
            }
        } else {
            run_row(t, now_ms);
        }
    }
    if (out != NULL) {
        fill_out(t, out);
    }
}

void jiga_triflex_abort(jiga_triflex_t *t, uint32_t now_ms, jiga_out_t *out)
{
    (void)now_ms;
    if (t->state == JIGA_RUN_RUNNING) {
        finish(t, JIGA_RUN_FAIL, JIGA_FAIL_ABORTED);
    }
    if (out != NULL) {
        fill_out(t, out);
    }
}
