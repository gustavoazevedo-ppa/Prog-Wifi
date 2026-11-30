/* jiga_legero: Pop / Legero jig test sequencer (pure C, see jiga_legero.h). */

#include "jiga_legero.h"

#include <string.h>

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#define CMD_MOTOR_OPPOSITE 0
#define CMD_MOTOR_ON 1
#define CMD_MOTOR_OFF 2
#define CMD_CONFIG 6
#define CMD_END_STROKE 7
#define CMD_REST 11

/* One row per command: cmd1, cmd2, hold in U, check done at the end of the hold. */
const jiga_step_t jiga_legero_cycle_steps[] = {
    { CMD_CONFIG,          1,  100, JIGA_CHK_ENC_B   },
    { CMD_REST,            1,    0, JIGA_CHK_NONE    },
    { CMD_MOTOR_ON,        1, 1000, JIGA_CHK_ENC_A   },
    { CMD_MOTOR_ON,        1, 1000, JIGA_CHK_ENC_CMP },
    { CMD_MOTOR_OFF,       1,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OFF,       1,   10, JIGA_CHK_NONE    },
    { CMD_REST,            1,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OPPOSITE,  1, 1000, JIGA_CHK_NONE    },
    { CMD_MOTOR_OPPOSITE,  1, 1000, JIGA_CHK_NONE    },
    { CMD_REST,            1,   10, JIGA_CHK_NONE    },
    { CMD_MOTOR_OFF,       1,   10, JIGA_CHK_NONE    },
    { CMD_REST,            1,    0, JIGA_CHK_NONE    },
};
const unsigned jiga_legero_cycle_step_count = ARRAY_LEN(jiga_legero_cycle_steps);

const jiga_step_t jiga_legero_final_steps[] = {
    { CMD_END_STROKE,      1,   50, JIGA_CHK_NONE    },
    { CMD_CONFIG,          1,  100, JIGA_CHK_OK      },
};
const unsigned jiga_legero_final_step_count = ARRAY_LEN(jiga_legero_final_steps);

static const jiga_step_t *current_step(const jiga_legero_t *t)
{
    return t->in_final ? &jiga_legero_final_steps[t->index]
                       : &jiga_legero_cycle_steps[t->index];
}

static void begin_step(jiga_legero_t *t, uint32_t now_ms)
{
    t->t_step = now_ms;
    t->rx_in_step = false;
}

static void finish(jiga_legero_t *t, jiga_run_t state, jiga_fail_t reason)
{
    t->state = state;
    t->reason = reason;
}

void jiga_legero_init(jiga_legero_t *t)
{
    memset(t, 0, sizeof(*t));
    t->resp_timeout_ms = JIGA_LEGERO_RESP_TIMEOUT_MS;
    t->total_limit_ms = JIGA_LEGERO_TOTAL_LIMIT_MS;
}

void jiga_legero_start(jiga_legero_t *t, uint32_t now_ms)
{
    uint32_t resp_timeout = t->resp_timeout_ms;
    uint32_t total_limit = t->total_limit_ms;

    jiga_legero_init(t);
    t->resp_timeout_ms = resp_timeout ? resp_timeout : JIGA_LEGERO_RESP_TIMEOUT_MS;
    t->total_limit_ms = total_limit ? total_limit : JIGA_LEGERO_TOTAL_LIMIT_MS;
    t->t_start = now_ms;
    t->t_rx = now_ms;
    begin_step(t, now_ms);
}

void jiga_legero_on_response(jiga_legero_t *t, const jiga_response_t *r, uint32_t now_ms)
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
static bool apply_check(jiga_legero_t *t, jiga_check_t check)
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

static void advance(jiga_legero_t *t, uint32_t now_ms)
{
    t->index++;
    if (!t->in_final)
    {
        if (t->index >= jiga_legero_cycle_step_count)
        {
            t->index = 0;
            t->cycle++;
            if (t->cycle >= JIGA_LEGERO_CYCLES)
            {
                t->in_final = true;
            }
        }
    }
    else if (t->index >= jiga_legero_final_step_count)
    {
        finish(t, JIGA_RUN_PASS, JIGA_FAIL_NONE);
        return;
    }
    begin_step(t, now_ms);
}

static void fill_out(const jiga_legero_t *t, jiga_legero_out_t *out)
{
    memset(out, 0, sizeof(*out));
    out->state = t->state;
    out->reason = t->reason;
    out->cycle = t->cycle;
    out->enc_a = t->enc_a;
    out->enc_b = t->enc_b;
    if (t->state == JIGA_RUN_RUNNING)
    {
        const jiga_step_t *s = current_step(t);
        out->cmd1 = s->cmd1;
        out->cmd2 = s->cmd2;
    }
    else
    {
        out->stop_len = 2;
        out->stop_cmd1[0] = CMD_MOTOR_OFF;
        out->stop_cmd1[1] = CMD_REST;
        out->stop_cmd2 = 1;
    }
}

void jiga_legero_poll(jiga_legero_t *t, uint32_t now_ms, jiga_legero_out_t *out)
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
                uint32_t hold_ms = (uint32_t)s->hold_u * JIGA_LEGERO_MS_PER_U;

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

void jiga_legero_abort(jiga_legero_t *t, uint32_t now_ms, jiga_legero_out_t *out)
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

const char *jiga_legero_fail_str(jiga_fail_t reason)
{
    switch (reason)
    {
    case JIGA_FAIL_NONE:
        return "none";
    case JIGA_FAIL_ENC_STUCK:
        return "encoder did not change with the motor on";
    case JIGA_FAIL_NO_RESPONSE:
        return "no response from the product";
    case JIGA_FAIL_CONFIG_NOT_OK:
        return "config command not answered with OK";
    case JIGA_FAIL_TOTAL_TIMEOUT:
        return "total run time limit exceeded";
    case JIGA_FAIL_ABORTED:
        return "aborted";
    default:
        return "unknown";
    }
}
