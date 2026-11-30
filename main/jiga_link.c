/*
 * Jig link task. See jiga_link.h.
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "jiga_pop.h"
#include "jiga_link.h"
#include "jiga_run.h"
#include "jiga_triflex.h"
#include "jiga_wire.h"
#include "selector_bridge.h"

#define TAG "JIGA_LINK"

#define JIGA_UART UART_NUM_2 // installed and configured by the panel port (selector_port.c)
#define LINK_TASK_STACK 4096
// Above the application tasks (httpd, bridge, ports), below the Wi-Fi / lwIP system tasks
#define LINK_TASK_PRIO 12
#define SUSPEND_WAIT_MS 200
// TODO(J1): how long the central tolerates a silent line is unknown. 100 ms between repeats is a guess
// (the jig repeats the request when no response comes; its period is not documented).
#define RETX_MS 100
#define STOP_WAIT_MS 500 // per stop request: wait for a response this long, repeating the request
#define RX_CHUNK 16

static TaskHandle_t s_task;
static volatile bool s_busy;
static jiga_link_done_cb_t s_done;
static jiga_test_t s_test;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

// Builds the frame of a request for the family of the running test
static void send_request(jiga_family_t family, const jiga_request_t *r)
{
    uint8_t req[JIGA_MAX_FRAME];
    size_t len = 0;

    if (family == JIGA_FAMILY_POP)
    {
        len = jiga_wire_build_request(JIGA_FAMILY_POP, r->cmd1, r->cmd2, r->cmd3, req, sizeof(req));
    }
    else if (family == JIGA_FAMILY_TRIFLEX)
    {
        len = jiga_wire_build_triflex_request(r->id, r->cmd1, req, sizeof(req));
    }
    if (len > 0)
    {
        uart_write_bytes(JIGA_UART, (const char *)req, len);
    }
}

// Runner wrapper: one interface over the steppers of each family (Pop, Triflex)
typedef struct
{
    jiga_family_t family;
    union
    {
        jiga_pop_t pop;
        jiga_triflex_t triflex;
    } u;
} runner_t;

static bool runner_init(runner_t *r, jiga_test_t test)
{
    const jiga_pop_def_t *pop_def = jiga_pop_def_for(test);
    const jiga_triflex_def_t *tf_def = jiga_triflex_def_for(test);

    if (pop_def != NULL)
    {
        r->family = JIGA_FAMILY_POP;
        jiga_pop_init(&r->u.pop, pop_def);
        return true;
    }
    if (tf_def != NULL)
    {
        r->family = JIGA_FAMILY_TRIFLEX;
        jiga_triflex_init(&r->u.triflex, tf_def);
        return true;
    }
    return false;
}

static void runner_start(runner_t *r, uint32_t now)
{
    if (r->family == JIGA_FAMILY_TRIFLEX)
    {
        jiga_triflex_start(&r->u.triflex, now);
    }
    else
    {
        jiga_pop_start(&r->u.pop, now);
    }
}

static void runner_on_response(runner_t *r, const jiga_response_t *resp, uint32_t now)
{
    if (r->family == JIGA_FAMILY_TRIFLEX)
    {
        jiga_triflex_on_response(&r->u.triflex, resp, now);
    }
    else
    {
        jiga_pop_on_response(&r->u.pop, resp, now);
    }
}

static void runner_poll(runner_t *r, uint32_t now, jiga_out_t *out)
{
    if (r->family == JIGA_FAMILY_TRIFLEX)
    {
        jiga_triflex_poll(&r->u.triflex, now, out);
    }
    else
    {
        jiga_pop_poll(&r->u.pop, now, out);
    }
}

// Reads what is in the driver and feeds the parser. True when at least one response was accepted
// (every accepted response is also given to the stepper when t is not NULL).
static bool read_responses(jiga_parser_t *parser, runner_t *t)
{
    uint8_t buf[RX_CHUNK];
    bool any = false;
    int n = uart_read_bytes(JIGA_UART, buf, sizeof(buf), 1); // one tick at most: the loop stays tight

    for (int i = 0; i < n; i++)
    {
        jiga_response_t resp;
        if (jiga_wire_parser_feed(parser, buf[i], &resp))
        {
            any = true;
            if (t != NULL)
            {
                runner_on_response(t, &resp, now_ms());
            }
        }
    }
    return any;
}

// Safe-stop sequence: each request is repeated every RETX_MS until a response comes or STOP_WAIT_MS
// passes. A response only confirms a stop request when it arrives after that request was written, so
// the driver input and the parser are cleared first (the reply to the last run request, or to the
// previous stop request, may still be buffered). A Triflex stop is a single request.
static void send_stop(const jiga_out_t *out, jiga_parser_t *parser)
{
    for (uint8_t i = 0; i < out->stop_len && i < 2; i++)
    {
        uint32_t t0;
        uint32_t last;
        bool got = false;

        uart_flush_input(JIGA_UART);
        jiga_wire_parser_reset(parser);
        t0 = now_ms();
        last = t0;
        send_request(out->family, &out->stop[i]);
        while (!got && (uint32_t)(now_ms() - t0) < STOP_WAIT_MS)
        {
            got = read_responses(parser, NULL);
            if (!got && (uint32_t)(now_ms() - last) >= RETX_MS)
            {
                last = now_ms();
                send_request(out->family, &out->stop[i]);
            }
        }
        if (!got)
        {
            ESP_LOGW(TAG, "No response to stop request %u (CMD1=%u)", (unsigned)i, (unsigned)out->stop[i].cmd1);
        }
    }
}

// Returns true on a pass; reason gets the failure text
static bool run_test(char *reason, size_t reason_cap)
{
    runner_t t;
    jiga_out_t out;
    jiga_parser_t parser;

    if (!runner_init(&t, s_test))
    {
        snprintf(reason, reason_cap, "no jig test for this model");
        return false;
    }
    jiga_wire_parser_init(&parser, t.family);
    uart_flush_input(JIGA_UART);
    runner_start(&t, now_ms());

    uint32_t last_tx = 0;
    bool first = true;
    uint8_t sent1 = 0xFF, sent2 = 0xFF;

    while (1)
    {
        bool resp = read_responses(&parser, &t);
        uint32_t now = now_ms();

        runner_poll(&t, now, &out);
        if (out.state != JIGA_RUN_RUNNING)
        {
            break;
        }

        // Lockstep: the next request goes out as soon as a response is in (carrying the current command),
        // and the last one is repeated when none comes.
        if (first || resp || (uint32_t)(now - last_tx) >= RETX_MS)
        {
            if (first || out.req.cmd1 != sent1 || out.req.cmd2 != sent2)
            {
                ESP_LOGI(TAG, "Step: ID=%u CMD1=%u CMD2=%u cycle %u", (unsigned)out.req.id, (unsigned)out.req.cmd1,
                         (unsigned)out.req.cmd2, (unsigned)out.cycle);
            }
            send_request(out.family, &out.req);
            sent1 = out.req.cmd1;
            sent2 = out.req.cmd2;
            last_tx = now;
            first = false;
        }
    }

    bool pass = out.state == JIGA_RUN_PASS;
    ESP_LOGI(TAG, "Run ended: %s%s%s", pass ? "PASS" : "FAIL", pass ? "" : ": ",
             pass ? "" : jiga_fail_str(out.reason));
    send_stop(&out, &parser); // on every exit, pass or fail

    if (pass)
    {
        reason[0] = '\0';
    }
    else
    {
        snprintf(reason, reason_cap, "%s", jiga_fail_str(out.reason));
    }
    return pass;
}

static void link_task(void *arg)
{
    (void)arg;
    while (1)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        char reason[48] = "";
        bool pass = false;

        // TODO(J5): the handover is the straightforward one: the panel port stops using UART2 and the
        // jig requests go out at once. Unconfirmed on hardware: what the central does while it switches
        // from master to slave mode, and whether it takes jig requests while it repeats its start screen (J3).
        if (!selector_bridge_suspend_central(true, SUSPEND_WAIT_MS))
        {
            ESP_LOGE(TAG, "Could not take UART2 from the selector bridge");
            snprintf(reason, sizeof(reason), "selector link unavailable");
        }
        else
        {
            pass = run_test(reason, sizeof(reason));
        }

        // The Prog is mute from here: the central falls back to the selector dialect by its timeout
        // (J1). The bridge resumes with its reply gate closed (the menu), so it does not answer either.
        if (!selector_bridge_suspend_central(false, SUSPEND_WAIT_MS))
        {
            ESP_LOGE(TAG, "The selector bridge did not confirm the resume");
        }

        jiga_link_done_cb_t done = s_done;
        // Free the link before reporting: a Stinger that sees the result may post the next run at once
        s_busy = false;
        if (done != NULL)
        {
            done(pass, reason);
        }
    }
}

bool jiga_link_start(jiga_test_t test, jiga_link_done_cb_t done)
{
    if (!jiga_link_supports(test) || s_busy)
    {
        return false;
    }
    if (s_task == NULL &&
        xTaskCreate(link_task, "jiga_link", LINK_TASK_STACK, NULL, LINK_TASK_PRIO, &s_task) != pdPASS)
    {
        ESP_LOGE(TAG, "Task create failed");
        s_task = NULL;
        return false;
    }
    s_test = test;
    s_done = done;
    s_busy = true;
    xTaskNotifyGive(s_task);
    return true;
}

bool jiga_link_supports(jiga_test_t test)
{
    return jiga_pop_def_for(test) != NULL || jiga_triflex_def_for(test) != NULL;
}

bool jiga_link_busy(void)
{
    return s_busy;
}
