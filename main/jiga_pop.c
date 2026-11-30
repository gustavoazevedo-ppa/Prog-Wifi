/* jiga_pop: table driven Pop family jig test sequencer (pure C, see jiga_pop.h). */

#include "jiga_pop.h"

#include <string.h>

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#define CMD_MOTOR_OPPOSITE 0
#define CMD_MOTOR_ON 1
#define CMD_MOTOR_OFF 2
#define CMD_CONFIG 6
#define CMD_END_STROKE 7
#define CMD_REST 11

#define LEGERO_CYCLES 3
#define LEGERO_CMD2 1

/* One row per command: cmd1, cmd2, hold in U, check done at the end of the hold. */
static const jiga_step_t s_legero_cycle[] = {
    { CMD_CONFIG,          LEGERO_CMD2,  100, JIGA_CHK_ENC_B   },
    { CMD_REST,            LEGERO_CMD2,    0, JIGA_CHK_NONE    },
    { CMD_MOTOR_ON,        LEGERO_CMD2, 1000, JIGA_CHK_ENC_A   },
    { CMD_MOTOR_ON,        LEGERO_CMD2, 1000, JIGA_CHK_ENC_CMP },
    { CMD_MOTOR_OFF,       LEGERO_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OFF,       LEGERO_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_REST,            LEGERO_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OPPOSITE,  LEGERO_CMD2, 1000, JIGA_CHK_NONE    },
    { CMD_MOTOR_OPPOSITE,  LEGERO_CMD2, 1000, JIGA_CHK_NONE    },
    { CMD_REST,            LEGERO_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OFF,       LEGERO_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_REST,            LEGERO_CMD2,    0, JIGA_CHK_NONE    },
};

static const jiga_step_t s_legero_final[] = {
    { CMD_END_STROKE,      LEGERO_CMD2,   50, JIGA_CHK_NONE    },
    { CMD_CONFIG,          LEGERO_CMD2,  100, JIGA_CHK_OK      },
};

static const jiga_pop_def_t s_legero_def = {
    "legero",
    s_legero_cycle, ARRAY_LEN(s_legero_cycle),
    s_legero_final, ARRAY_LEN(s_legero_final),
    LEGERO_CYCLES,
    LEGERO_CMD2,
};

/*
 * Agility Hibrida V1.4-V1.7 and Axis V1.0-V1.2: same rows as Legero with
 * CMD2 = 0 everywhere (docs/jiga-familia-agility-hibrida-axis.md), the safe
 * stop included.
 */
#define HIBRIDA_AXIS_CYCLES 3
#define HIBRIDA_AXIS_CMD2 0

static const jiga_step_t s_hibrida_axis_cycle[] = {
    { CMD_CONFIG,          HIBRIDA_AXIS_CMD2,  100, JIGA_CHK_ENC_B   },
    { CMD_REST,            HIBRIDA_AXIS_CMD2,    0, JIGA_CHK_NONE    },
    { CMD_MOTOR_ON,        HIBRIDA_AXIS_CMD2, 1000, JIGA_CHK_ENC_A   },
    { CMD_MOTOR_ON,        HIBRIDA_AXIS_CMD2, 1000, JIGA_CHK_ENC_CMP },
    { CMD_MOTOR_OFF,       HIBRIDA_AXIS_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OFF,       HIBRIDA_AXIS_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_REST,            HIBRIDA_AXIS_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OPPOSITE,  HIBRIDA_AXIS_CMD2, 1000, JIGA_CHK_NONE    },
    { CMD_MOTOR_OPPOSITE,  HIBRIDA_AXIS_CMD2, 1000, JIGA_CHK_NONE    },
    { CMD_REST,            HIBRIDA_AXIS_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OFF,       HIBRIDA_AXIS_CMD2,   10, JIGA_CHK_NONE    },
    { CMD_REST,            HIBRIDA_AXIS_CMD2,    0, JIGA_CHK_NONE    },
};

static const jiga_step_t s_hibrida_axis_final[] = {
    { CMD_END_STROKE,      HIBRIDA_AXIS_CMD2,   50, JIGA_CHK_NONE    },
    { CMD_CONFIG,          HIBRIDA_AXIS_CMD2,  100, JIGA_CHK_OK      },
};

static const jiga_pop_def_t s_hibrida_axis_def = {
    "hibrida_axis",
    s_hibrida_axis_cycle, ARRAY_LEN(s_hibrida_axis_cycle),
    s_hibrida_axis_final, ARRAY_LEN(s_hibrida_axis_final),
    HIBRIDA_AXIS_CYCLES,
    HIBRIDA_AXIS_CMD2,
};

/*
 * Agility SP V1.0-V1.3 (docs/jiga-familia-agility-sp.md): no encoder check and
 * no fail path in the original. The Prog only adds the response timeout, the
 * total limit and the final OK check. CMD2 = 0: the original inherits CMD2
 * from the previous test, 0 is the clean value (open question J9/J10).
 */
#define SP_CYCLES 3
#define SP_CMD2 0

static const jiga_step_t s_sp_cycle[] = {
    { CMD_REST,            SP_CMD2,  100, JIGA_CHK_NONE },
    { CMD_MOTOR_ON,        SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_MOTOR_ON,        SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_MOTOR_OFF,       SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_MOTOR_OFF,       SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_REST,            SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_MOTOR_OPPOSITE,  SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_MOTOR_OPPOSITE,  SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_MOTOR_OFF,       SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_MOTOR_OFF,       SP_CMD2, 1000, JIGA_CHK_NONE },
    { CMD_REST,            SP_CMD2, 1000, JIGA_CHK_NONE },
};

static const jiga_step_t s_sp_final[] = {
    { CMD_END_STROKE,      SP_CMD2,   50, JIGA_CHK_NONE },
    { CMD_CONFIG,          SP_CMD2,  100, JIGA_CHK_OK   },
};

static const jiga_pop_def_t s_sp_def = {
    "sp",
    s_sp_cycle, ARRAY_LEN(s_sp_cycle),
    s_sp_final, ARRAY_LEN(s_sp_final),
    SP_CYCLES,
    SP_CMD2,
};

const jiga_pop_def_t *jiga_pop_def_for(jiga_test_t test)
{
    switch (test)
    {
    case JIGA_TEST_LEGERO:
        return &s_legero_def;
    case JIGA_TEST_HIBRIDA_AXIS:
        return &s_hibrida_axis_def;
    case JIGA_TEST_SP:
        return &s_sp_def;
    default:
        return NULL;
    }
}

static uint32_t sum_hold_u(const jiga_step_t *steps, unsigned count)
{
    uint32_t sum = 0;

    for (unsigned i = 0; i < count; i++)
    {
        sum += steps[i].hold_u;
    }
    return sum;
}

static uint32_t total_limit_for(const jiga_pop_def_t *def)
{
    uint32_t u = sum_hold_u(def->cycle, def->cycle_count) * def->cycles +
                 sum_hold_u(def->final, def->final_count);

    return u * JIGA_MS_PER_U + JIGA_TOTAL_MARGIN_MS;
}

static const jiga_step_t *current_step(const jiga_pop_t *t)
{
    return t->in_final ? &t->def->final[t->index] : &t->def->cycle[t->index];
}

static void begin_step(jiga_pop_t *t, uint32_t now_ms)
{
    t->t_step = now_ms;
    t->rx_in_step = false;
}

static void finish(jiga_pop_t *t, jiga_run_t state, jiga_fail_t reason)
{
    t->state = state;
    t->reason = reason;
}

void jiga_pop_init(jiga_pop_t *t, const jiga_pop_def_t *def)
{
    memset(t, 0, sizeof(*t));
    t->def = def;
    t->resp_timeout_ms = JIGA_POP_RESP_TIMEOUT_MS;
    t->total_limit_ms = total_limit_for(def);
}

void jiga_pop_start(jiga_pop_t *t, uint32_t now_ms)
{
    uint32_t resp_timeout = t->resp_timeout_ms;
    uint32_t total_limit = t->total_limit_ms;

    jiga_pop_init(t, t->def);
    t->resp_timeout_ms = resp_timeout ? resp_timeout : JIGA_POP_RESP_TIMEOUT_MS;
    t->total_limit_ms = total_limit ? total_limit : total_limit_for(t->def);
    t->t_start = now_ms;
    t->t_rx = now_ms;
    begin_step(t, now_ms);
}

void jiga_pop_on_response(jiga_pop_t *t, const jiga_response_t *r, uint32_t now_ms)
{
    if (t->state != JIGA_RUN_RUNNING || r == NULL || r->family != JIGA_FAMILY_POP)
    {
        return;
    }
    t->t_rx = now_ms;
    t->rx_in_step = true;
    t->last_enc = jiga_wire_pop_encoder(r);
    t->last_ok = jiga_wire_pop_is_ok(r);
}

/* Applies the check of the finished step; returns false when the run fails. */
static bool apply_check(jiga_pop_t *t, jiga_check_t check)
{
    switch (check)
    {
    case JIGA_CHK_ENC_B:
        t->enc_b = t->last_enc;
        break;
    case JIGA_CHK_ENC_A:
        t->enc_a = t->last_enc;
        break;
    case JIGA_CHK_ENC_CMP:
        if (t->enc_a == t->enc_b)
        {
            finish(t, JIGA_RUN_FAIL, JIGA_FAIL_ENC_STUCK);
            return false;
        }
        break;
    case JIGA_CHK_OK:
        if (!t->last_ok)
        {
            finish(t, JIGA_RUN_FAIL, JIGA_FAIL_CONFIG_NOT_OK);
            return false;
        }
        break;
    case JIGA_CHK_NONE:
    default:
        break;
    }
    return true;
}

static void advance(jiga_pop_t *t, uint32_t now_ms)
{
    t->index++;
    if (!t->in_final)
    {
        if (t->index >= t->def->cycle_count)
        {
            t->index = 0;
            t->cycle++;
            if (t->cycle >= t->def->cycles)
            {
                t->in_final = true;
            }
        }
    }
    else if (t->index >= t->def->final_count)
    {
        finish(t, JIGA_RUN_PASS, JIGA_FAIL_NONE);
        return;
    }
    begin_step(t, now_ms);
}

static void fill_out(const jiga_pop_t *t, jiga_out_t *out)
{
    memset(out, 0, sizeof(*out));
    out->state = t->state;
    out->reason = t->reason;
    out->family = JIGA_FAMILY_POP;
    out->cycle = t->cycle;
    if (t->state == JIGA_RUN_RUNNING)
    {
        const jiga_step_t *s = current_step(t);
        out->req.cmd1 = s->cmd1;
        out->req.cmd2 = s->cmd2;
    }
    else
    {
        out->stop_len = 2;
        out->stop[0].cmd1 = CMD_MOTOR_OFF;
        out->stop[0].cmd2 = t->def->stop_cmd2;
        out->stop[1].cmd1 = CMD_REST;
        out->stop[1].cmd2 = t->def->stop_cmd2;
    }
}

void jiga_pop_poll(jiga_pop_t *t, uint32_t now_ms, jiga_out_t *out)
{
    if (t->state == JIGA_RUN_RUNNING)
    {
        if ((uint32_t)(now_ms - t->t_start) >= t->total_limit_ms)
        {
            finish(t, JIGA_RUN_FAIL, JIGA_FAIL_TOTAL_TIMEOUT);
        }
        else if ((uint32_t)(now_ms - t->t_rx) >= t->resp_timeout_ms)
        {
            finish(t, JIGA_RUN_FAIL, JIGA_FAIL_NO_RESPONSE);
        }
        else
        {
            while (t->state == JIGA_RUN_RUNNING && t->rx_in_step)
            {
                const jiga_step_t *s = current_step(t);
                uint32_t hold_ms = (uint32_t)s->hold_u * JIGA_MS_PER_U;

                if ((uint32_t)(now_ms - t->t_step) < hold_ms)
                {
                    break;
                }
                if (!apply_check(t, s->check))
                {
                    break;
                }
                advance(t, now_ms);
            }
        }
    }
    if (out != NULL)
    {
        fill_out(t, out);
    }
}

void jiga_pop_abort(jiga_pop_t *t, uint32_t now_ms, jiga_out_t *out)
{
    (void)now_ms;
    if (t->state == JIGA_RUN_RUNNING)
    {
        finish(t, JIGA_RUN_FAIL, JIGA_FAIL_ABORTED);
    }
    if (out != NULL)
    {
        fill_out(t, out);
    }
}
