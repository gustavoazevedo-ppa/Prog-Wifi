/*
 * jiga_run: types shared by every jig test stepper (jiga_pop, jiga_triflex)
 * and by jiga_link. Pure C, no ESP-IDF dependency.
 */

#ifndef JIGA_RUN_H
#define JIGA_RUN_H

#include <stdbool.h>
#include <stdint.h>

#include "jiga_wire.h"

/* Real duration of the jig's wait unit "U". The original firmware counts main
 * loop turns (~15 per U), so the real value is not known. CALIBRATE ON THE
 * BENCH (open question J6): the Legero cycle is ~4150 U (~12600 U per run).
 * Rough observation: the original jig takes about 1 min on a Legero, which
 * suggests ~5 ms per U. A note in the docs quotes "1000U = 5 s" from the jig
 * source, not verified. Measure the 1000U motor-on hold with a Saleae. */
#ifndef JIGA_MS_PER_U
#define JIGA_MS_PER_U 5
#endif

/* Margin added to the computed total run limit. */
#define JIGA_TOTAL_MARGIN_MS 10000

typedef enum
{
    JIGA_TEST_NONE = 0, /* recognised model with no jig test implemented */
    JIGA_TEST_LEGERO,
    JIGA_TEST_HIBRIDA_AXIS, /* Agility Hibrida V1.4-V1.7 and Axis V1.0-V1.2 */
    JIGA_TEST_SP, /* Agility SP V1.0-V1.3, no encoder check */
    JIGA_TEST_STUB, /* Agility Cancela V1.3-V1.6: recognised, test undefined, never run */
    JIGA_TEST_FULL_RANGE, /* Triflex Full Range: id 'C', command set 10 */
    JIGA_TEST_CONNECT, /* Triflex Connect: id 'C', set 20 (banner path, J12) */
    JIGA_TEST_FACILITY /* Triflex Facility / Facility Axis: id 'L', set 20 */
} jiga_test_t;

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
    JIGA_FAIL_ABORTED,
    JIGA_FAIL_ENC_NO_PULSE, /* motor commanded but the encoder did not change for 5 s */
    JIGA_FAIL_WINDOW_TIMEOUT /* encoder did not reach the expected position window in time */
} jiga_fail_t;

/* Pop: id unused (0), cmd1 / cmd2 / cmd3 as the jig sends them.
 * Triflex: id = 'C' or 'L', cmd1 = CmdJiga, cmd2 / cmd3 unused. */
typedef struct
{
    uint8_t id;
    uint8_t cmd1;
    uint8_t cmd2;
    uint8_t cmd3;
} jiga_request_t;

typedef struct
{
    jiga_run_t state;
    jiga_fail_t reason;
    jiga_family_t family;
    jiga_request_t req; /* request to send while RUNNING */
    uint8_t stop_len; /* 0 while running, else the length of stop[] */
    jiga_request_t stop[2]; /* safe-stop sequence, sent in order, on EVERY exit */
    uint8_t cycle; /* 0-based cycle in progress */
} jiga_out_t;

/* Short ASCII text for a failure reason. */
const char *jiga_fail_str(jiga_fail_t reason);

#endif /* JIGA_RUN_H */
