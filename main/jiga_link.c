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
#include "jiga_legero.h"
#include "jiga_link.h"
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

static void send_request(uint8_t cmd1, uint8_t cmd2, uint8_t cmd3)
{
    uint8_t req[JIGA_POP_REQ_LEN];
    size_t len = jiga_wire_build_request(JIGA_FAMILY_POP, cmd1, cmd2, cmd3, req, sizeof(req));
    if (len > 0)
    {
        uart_write_bytes(JIGA_UART, (const char *)req, len);
    }
}

// Reads what is in the driver and feeds the parser. True when at least one response was accepted
// (every accepted response is also given to the stepper when t is not NULL).
static bool read_responses(jiga_parser_t *parser, jiga_legero_t *t)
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
                jiga_legero_on_response(t, &resp, now_ms());
            }
        }
    }
    return any;
}

// Safe-stop sequence: each request is repeated until a response comes or STOP_WAIT_MS passes
static void send_stop(const jiga_legero_out_t *out, jiga_parser_t *parser)
{
    for (uint8_t i = 0; i < out->stop_len && i < 2; i++)
    {
        uint32_t t0 = now_ms();
        uint32_t last = t0;
        bool got = false;

        send_request(out->stop_cmd1[i], out->stop_cmd2, 0);
        while (!got && (uint32_t)(now_ms() - t0) < STOP_WAIT_MS)
        {
            got = read_responses(parser, NULL);
            if (!got && (uint32_t)(now_ms() - last) >= RETX_MS)
            {
                last = now_ms();
                send_request(out->stop_cmd1[i], out->stop_cmd2, 0);
            }
        }
        if (!got)
        {
            ESP_LOGW(TAG, "No response to stop request %u (CMD1=%u)", (unsigned)i, (unsigned)out->stop_cmd1[i]);
        }
    }
}

// Returns true on a pass; reason gets the failure text
static bool run_test(char *reason, size_t reason_cap)
{
    jiga_legero_t t;
    jiga_legero_out_t out;
    jiga_parser_t parser;

    jiga_wire_parser_init(&parser, JIGA_FAMILY_POP);
    jiga_legero_init(&t);
    uart_flush_input(JIGA_UART);
    jiga_legero_start(&t, now_ms());

    uint32_t last_tx = 0;
    bool first = true;
    uint8_t sent1 = 0xFF, sent2 = 0xFF;

    while (1)
    {
        bool resp = read_responses(&parser, &t);
        uint32_t now = now_ms();

        jiga_legero_poll(&t, now, &out);
        if (out.state != JIGA_RUN_RUNNING)
        {
            break;
        }

        // Lockstep: the next request goes out as soon as a response is in (carrying the current command),
        // and the last one is repeated when none comes.
        if (first || resp || (uint32_t)(now - last_tx) >= RETX_MS)
        {
            if (first || out.cmd1 != sent1 || out.cmd2 != sent2)
            {
                ESP_LOGI(TAG, "Step: CMD1=%u CMD2=%u cycle %u", (unsigned)out.cmd1, (unsigned)out.cmd2,
                         (unsigned)out.cycle);
            }
            send_request(out.cmd1, out.cmd2, out.cmd3);
            sent1 = out.cmd1;
            sent2 = out.cmd2;
            last_tx = now;
            first = false;
        }
    }

    bool pass = out.state == JIGA_RUN_PASS;
    ESP_LOGI(TAG, "Run ended: %s%s%s", pass ? "PASS" : "FAIL", pass ? "" : ": ",
             pass ? "" : jiga_legero_fail_str(out.reason));
    send_stop(&out, &parser); // on every exit, pass or fail

    if (pass)
    {
        reason[0] = '\0';
    }
    else
    {
        snprintf(reason, reason_cap, "%s", jiga_legero_fail_str(out.reason));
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
    if (test != JIGA_TEST_LEGERO || s_busy)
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

bool jiga_link_busy(void)
{
    return s_busy;
}
