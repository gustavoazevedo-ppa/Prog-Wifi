/* Host unit tests for jiga_wire, jiga_pop, jiga_triflex and jiga_models. See tests/run_host_tests.ps1. */

#include <stdio.h>
#include <string.h>

#include "jiga_pop.h"
#include "jiga_triflex.h"
#include "jiga_run.h"
#include "jiga_models.h"
#include "jiga_wire.h"

/* Simulated time budgets, scaled with the wait unit so they hold for any JIGA_MS_PER_U. */
#define SIM_MS_SHORT (60000u * JIGA_MS_PER_U)
#define SIM_MS_LONG (100000u * JIGA_MS_PER_U)

static int s_checks;
static int s_failed;

#define CHECK(cond)                                                          \
    do                                                                       \
    {                                                                        \
        s_checks++;                                                          \
        if (!(cond))                                                         \
        {                                                                    \
            s_failed++;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                    \
    } while (0)

/* ---------------- jiga_wire ---------------- */

static void build(uint8_t cmd1, uint8_t exp_cks)
{
    uint8_t f[8];
    CHECK(jiga_wire_build_request(JIGA_FAMILY_POP, cmd1, 1, 0, f, sizeof(f)) == 8);
    CHECK(f[0] == 0x7E && f[1] == 0x08 && f[2] == 'J' && f[3] == cmd1 && f[4] == 1 && f[5] == 0);
    CHECK(f[6] == exp_cks);
    CHECK(f[7] == 0x81);
}

static void make_resp(uint8_t *r, uint8_t enc, bool ok)
{
    memset(r, 0, 13);
    r[0] = 0x7E;
    r[1] = 0x0D;
    r[2] = 'J';
    r[9] = enc;
    if (ok)
    {
        r[4] = 'O';
        r[5] = 'K';
    }
}

static int feed_all(jiga_parser_t *p, const uint8_t *b, size_t n, jiga_response_t *out)
{
    int count = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (jiga_wire_parser_feed(p, b[i], out))
        {
            count++;
        }
    }
    return count;
}

static void test_wire(void)
{
    uint8_t f[8];
    uint8_t r[13];
    jiga_parser_t p;
    jiga_response_t resp;

    /* Frames from docs/jiga-familia-pop-legero.md. */
    build(6, 0xC4);
    build(11, 0xC9);
    build(1, 0xC3);
    build(2, 0xC0);
    build(0, 0xC2);
    build(7, 0xC5);

    CHECK(jiga_wire_build_request(JIGA_FAMILY_POP, 1, 1, 0, f, 7) == 0);
    CHECK(jiga_wire_build_request(JIGA_FAMILY_TRIFLEX, 1, 1, 0, f, sizeof(f)) == 0);

    jiga_wire_parser_init(&p, JIGA_FAMILY_POP);
    make_resp(r, 0x55, true);
    CHECK(feed_all(&p, r, 11, &resp) == 0);
    CHECK(jiga_wire_parser_feed(&p, r[11], &resp));
    CHECK(resp.len == 12);
    CHECK(jiga_wire_pop_encoder(&resp) == 0x55);
    CHECK(jiga_wire_pop_is_ok(&resp));

    make_resp(r, 0x10, false);
    CHECK(feed_all(&p, r, 13, &resp) == 1); /* 13th byte is ignored */
    CHECK(!jiga_wire_pop_is_ok(&resp));

    /* Garbage before the frame and a truncated frame followed by a good one. */
    {
        uint8_t stream[64];
        size_t n = 0;
        stream[n++] = 0x00;
        stream[n++] = 0xFF;
        stream[n++] = 0x7E; /* truncated start, then a new header */
        stream[n++] = 0x7E;
        stream[n++] = 0x0D;
        stream[n++] = 'X'; /* bad id */
        make_resp(r, 0x77, true);
        memcpy(stream + n, r, 13);
        n += 13;
        jiga_wire_parser_reset(&p);
        CHECK(feed_all(&p, stream, n, &resp) == 1);
        CHECK(jiga_wire_pop_encoder(&resp) == 0x77);
    }

    /* Wrong size byte: header, 0x7E (restart), good frame. */
    {
        uint8_t stream[32];
        size_t n = 0;
        stream[n++] = 0x7E;
        stream[n++] = 0x11;
        make_resp(r, 0x21, true);
        memcpy(stream + n, r, 13);
        n += 13;
        jiga_wire_parser_reset(&p);
        CHECK(feed_all(&p, stream, n, &resp) == 1);
        CHECK(jiga_wire_pop_encoder(&resp) == 0x21);
    }

    /* Encoder byte equal to the header value does not break the frame. */
    make_resp(r, 0x7E, true);
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, r, 13, &resp) == 1);
    CHECK(jiga_wire_pop_encoder(&resp) == 0x7E);

    /* Two frames back to back. */
    {
        uint8_t stream[26];
        make_resp(stream, 1, true);
        make_resp(stream + 13, 2, true);
        jiga_wire_parser_reset(&p);
        CHECK(feed_all(&p, stream, 26, &resp) == 2);
    }
}

/* ---------------- jiga_pop (Legero) ---------------- */

static jiga_response_t make_pop(uint8_t enc, bool ok)
{
    uint8_t raw[13];
    jiga_parser_t p;
    jiga_response_t resp;

    make_resp(raw, enc, ok);
    jiga_wire_parser_init(&p, JIGA_FAMILY_POP);
    memset(&resp, 0, sizeof(resp));
    feed_all(&p, raw, 13, &resp);
    return resp;
}

typedef struct
{
    uint8_t enc_step; /* encoder value reported, advanced per motor-on step */
    bool ok;
    bool silent; /* never answer */
    bool same_enc; /* encoder never changes */
    uint32_t answer_every_ms;
} sim_t;

/* Runs the sequencer with a simulated product. Returns the final output. */
static jiga_out_t run_sim(jiga_pop_t *t, sim_t *sim, uint32_t max_ms)
{
    jiga_out_t out;
    uint32_t now = 0;
    uint32_t last_ans = 0;
    uint8_t enc = 10;

    jiga_pop_start(t, now);
    jiga_pop_poll(t, now, &out);
    for (; now < max_ms && out.state == JIGA_RUN_RUNNING; now++)
    {
        if (!sim->silent && now - last_ans >= sim->answer_every_ms)
        {
            if (out.req.cmd1 == 1 && !sim->same_enc)
            {
                enc = (uint8_t)(enc + 3);
            }
            jiga_response_t r = make_pop(enc, sim->ok);
            jiga_pop_on_response(t, &r, now);
            last_ans = now;
        }
        jiga_pop_poll(t, now, &out);
    }
    return out;
}

static void check_safe_stop_cmd2(const jiga_out_t *o, uint8_t cmd2)
{
    CHECK(o->stop_len == 2);
    CHECK(o->stop[0].cmd1 == 2 && o->stop[1].cmd1 == 11);
    CHECK(o->stop[0].cmd2 == cmd2 && o->stop[1].cmd2 == cmd2);
}

static void check_safe_stop(const jiga_out_t *o)
{
    check_safe_stop_cmd2(o, 1);
}

/* ---------------- Triflex wire ---------------- */

static size_t tf_resp(uint8_t *r, uint8_t len, uint8_t id, uint16_t enc)
{
    memset(r, 0x11, len);
    r[0] = 0x7E;
    r[1] = len;
    r[2] = id;
    r[5] = (uint8_t)(enc >> 8);
    r[6] = (uint8_t)(enc & 0xFF);
    r[len - 2] = jiga_wire_checksum(r, (size_t)len - 2);
    r[len - 1] = 0x51;
    return len;
}

static void tf_req(uint8_t id, uint8_t cmd, uint8_t cks)
{
    uint8_t f[8];
    CHECK(jiga_wire_build_triflex_request(id, cmd, f, sizeof(f)) == 8);
    CHECK(f[0] == 0x7E && f[1] == 8 && f[2] == id && f[3] == 'T' && f[4] == cmd && f[5] == 0x20);
    CHECK(f[6] == cks && f[7] == 0x51);
}

static void test_triflex_wire(void)
{
    uint8_t f[8];
    uint8_t r[JIGA_MAX_FRAME];
    uint8_t s[96];
    jiga_parser_t p;
    jiga_response_t resp;
    size_t n;

    tf_req('C', 0x00, 0xBE);
    tf_req('L', 0x00, 0xB1);
    tf_req('C', 0x04, 0xBA);
    tf_req('C', 0x14, 0xAA);
    tf_req('L', 0x0C, 0xBD);
    tf_req('L', 0x18, 0xA9);
    tf_req('L', 0x04, 0xB5);
    tf_req('L', 0x10, 0xA1);
    CHECK(jiga_wire_build_triflex_request('J', 0, f, sizeof(f)) == 0);
    CHECK(jiga_wire_build_triflex_request('C', 0, f, 7) == 0);
    CHECK(jiga_wire_build_triflex_request('C', 0, NULL, 8) == 0);

    /* Both lengths parse. */
    jiga_wire_parser_init(&p, JIGA_FAMILY_TRIFLEX);
    tf_resp(r, 17, 'C', 0x1234);
    CHECK(feed_all(&p, r, 16, &resp) == 0);
    CHECK(jiga_wire_parser_feed(&p, r[16], &resp));
    CHECK(resp.len == 17 && resp.family == JIGA_FAMILY_TRIFLEX);
    CHECK(jiga_wire_triflex_encoder(&resp) == 0x1234);
    tf_resp(r, 19, 'L', 0xFF00);
    CHECK(feed_all(&p, r, 19, &resp) == 1);
    CHECK(resp.len == 19 && jiga_wire_triflex_encoder(&resp) == 0xFF00);
    tf_resp(r, 19, 'P', 1);
    CHECK(feed_all(&p, r, 19, &resp) == 1);
    tf_resp(r, 17, 0x00, 1);
    CHECK(feed_all(&p, r, 17, &resp) == 1);

    /* Encoder extraction. */
    {
        static const uint16_t v[] = { 0x0000, 0x00FF, 0x0100, 0xFFFF, 0xFF00 };
        for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++)
        {
            tf_resp(r, 17, 'C', v[i]);
            CHECK(feed_all(&p, r, 17, &resp) == 1);
            CHECK(jiga_wire_triflex_encoder(&resp) == v[i]);
        }
    }

    /* Bad checksum, bad stop, wrong size, wrong id. */
    tf_resp(r, 17, 'C', 5);
    r[15] ^= 0x01;
    CHECK(feed_all(&p, r, 17, &resp) == 0);
    tf_resp(r, 17, 'C', 5);
    r[16] = 0x50;
    CHECK(feed_all(&p, r, 17, &resp) == 0);
    tf_resp(r, 17, 'C', 5);
    r[1] = 0x12;
    CHECK(feed_all(&p, r, 17, &resp) == 0);
    tf_resp(r, 17, 'X', 5);
    CHECK(feed_all(&p, r, 17, &resp) == 0);

    /* Garbage before, truncated then good, header inside a rejected frame. */
    n = 0;
    s[n++] = 0x00;
    s[n++] = 0x55;
    n += tf_resp(s + n, 17, 'C', 0x0077);
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0077);

    n = 0;
    tf_resp(r, 17, 'C', 1);
    memcpy(s, r, 9);
    n = 9;
    n += tf_resp(s + n, 19, 'L', 0x0102);
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0102);

    /* A corrupted 19 byte frame swallows a good 17 byte frame behind its header. */
    n = 0;
    s[n++] = 0x7E;
    s[n++] = 0x13;
    s[n++] = 'L';
    n += tf_resp(s + n, 17, 'C', 0x0AAA);
    s[n++] = 0x00;
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0AAA);

    /* Two frames back to back. */
    n = tf_resp(s, 17, 'C', 1);
    n += tf_resp(s + n, 19, 'L', 2);
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 2);

    /* Resync: a corrupted 19 byte candidate whose tail holds the start of a good frame. */
    n = 0;
    s[n++] = 0x7E;
    s[n++] = 0x13;
    s[n++] = 'L';
    for (int i = 0; i < 7; i++)
    {
        s[n++] = 0x22;
    }
    n += tf_resp(s + n, 17, 'C', 0x0BBB); /* starts at byte 10, the candidate ends at byte 18 */
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0BBB);

    /* Resync: a bad checksum frame followed at once by a good one, and the other way round. */
    n = tf_resp(s, 17, 'C', 1);
    s[15] ^= 0x01;
    n += tf_resp(s + n, 19, 'L', 0x0CCC);
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0CCC && resp.len == 19);

    n = tf_resp(s, 19, 'L', 0x0DDD);
    n += tf_resp(s + n, 17, 'C', 2);
    s[n - 3] ^= 0x01;
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0DDD);

    /* Resync: runs of header bytes, a stop byte as the last byte of a bad frame, and a long
     * stream of bad frames followed by a good one (no byte of the good frame is lost). */
    n = 0;
    s[n++] = 0x7E;
    s[n++] = 0x7E;
    s[n++] = 0x7E;
    n += tf_resp(s + n, 17, 'C', 0x0EEE);
    jiga_wire_parser_reset(&p);
    CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0EEE);

    {
        uint8_t big[160];
        size_t bn = 0;

        for (int i = 0; i < 4; i++)
        {
            bn += tf_resp(big + bn, (i & 1) ? 19 : 17, 'C', (uint16_t)i);
            big[bn - 3] ^= 0x01; /* checksum byte of this frame is now wrong */
        }
        bn += tf_resp(big + bn, 19, 'L', 0x0FFF);
        jiga_wire_parser_reset(&p);
        CHECK(feed_all(&p, big, bn, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0FFF);
        /* The parser is idle after the good frame: the next frame is taken at once. */
        n = tf_resp(s, 17, 'C', 0x0123);
        CHECK(feed_all(&p, s, n, &resp) == 1 && jiga_wire_triflex_encoder(&resp) == 0x0123);
    }

    /* Pop is unchanged. */
    CHECK(jiga_wire_build_request(JIGA_FAMILY_TRIFLEX, 1, 1, 0, f, sizeof(f)) == 0);
    jiga_wire_parser_init(&p, JIGA_FAMILY_POP);
    make_resp(s, 0x33, true);
    CHECK(feed_all(&p, s, 13, &resp) == 1 && jiga_wire_pop_encoder(&resp) == 0x33);
}
static void test_legero(void)
{
    jiga_pop_t t;
    jiga_out_t o;
    sim_t sim;
    const jiga_pop_def_t *def = jiga_pop_def_for(JIGA_TEST_LEGERO);

    CHECK(def != NULL && def->cycle_count == 12 && def->final_count == 2 && def->cycles == 3);
    CHECK(jiga_pop_def_for(JIGA_TEST_NONE) == NULL);
    {
        uint32_t sum = 0;
        for (unsigned i = 0; i < def->cycle_count; i++)
        {
            sum += def->cycle[i].hold_u;
        }
        CHECK(sum == 4150);
        jiga_pop_init(&t, def);
        CHECK(t.total_limit_ms == (3 * 4150 + 150) * JIGA_MS_PER_U + JIGA_TOTAL_MARGIN_MS);
    }

    /* Full pass. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_PASS);
    CHECK(o.reason == JIGA_FAIL_NONE);
    check_safe_stop(&o);

    /* Running output has no stop sequence and carries the command. */
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    jiga_pop_start(&t, 0);
    jiga_pop_poll(&t, 0, &o);
    CHECK(o.state == JIGA_RUN_RUNNING && o.req.cmd1 == 6 && o.req.cmd2 == 1 && o.stop_len == 0);

    /* Encoder A equals B. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.same_enc = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ENC_STUCK);
    check_safe_stop(&o);

    /* Final config not answered with OK. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = false;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_CONFIG_NOT_OK);
    check_safe_stop(&o);

    /* Response timeout, no answer at all. */
    memset(&sim, 0, sizeof(sim));
    sim.silent = true;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_NO_RESPONSE);
    check_safe_stop(&o);

    /* Total time limit: product answers but the limit is short. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    t.total_limit_ms = 3000;
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_TOTAL_TIMEOUT);
    check_safe_stop(&o);

    /* Abort while running, and abort after the end keeps the result. */
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    jiga_pop_start(&t, 0);
    jiga_pop_abort(&t, 10, &o);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ABORTED);
    check_safe_stop(&o);

    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    jiga_pop_abort(&t, 99999, &o);
    CHECK(o.state == JIGA_RUN_PASS);
    check_safe_stop(&o);
}

/* ---------------- jiga_pop (Hibrida / Axis) ---------------- */

static void test_hibrida_axis(void)
{
    jiga_pop_t t;
    jiga_out_t o;
    sim_t sim;
    const jiga_pop_def_t *def = jiga_pop_def_for(JIGA_TEST_HIBRIDA_AXIS);
    const jiga_pop_def_t *legero = jiga_pop_def_for(JIGA_TEST_LEGERO);

    CHECK(def != NULL && def->cycle_count == 12 && def->final_count == 2 && def->cycles == 3);
    CHECK(def->stop_cmd2 == 0);
    CHECK(def != legero);

    /* Same rows as Legero except CMD2, which is 0 everywhere. */
    for (unsigned i = 0; def != NULL && i < def->cycle_count; i++)
    {
        CHECK(def->cycle[i].cmd1 == legero->cycle[i].cmd1);
        CHECK(def->cycle[i].hold_u == legero->cycle[i].hold_u);
        CHECK(def->cycle[i].check == legero->cycle[i].check);
        CHECK(def->cycle[i].cmd2 == 0);
    }
    for (unsigned i = 0; def != NULL && i < def->final_count; i++)
    {
        CHECK(def->final[i].cmd1 == legero->final[i].cmd1);
        CHECK(def->final[i].hold_u == legero->final[i].hold_u);
        CHECK(def->final[i].check == legero->final[i].check);
        CHECK(def->final[i].cmd2 == 0);
    }
    jiga_pop_init(&t, def);
    CHECK(t.total_limit_ms == (3 * 4150 + 150) * JIGA_MS_PER_U + JIGA_TOTAL_MARGIN_MS);

    /* First request carries CMD2 = 0. */
    jiga_pop_start(&t, 0);
    jiga_pop_poll(&t, 0, &o);
    CHECK(o.state == JIGA_RUN_RUNNING && o.req.cmd1 == 6 && o.req.cmd2 == 0 && o.stop_len == 0);

    /* Full pass. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_PASS && o.reason == JIGA_FAIL_NONE);
    check_safe_stop_cmd2(&o, 0);

    /* Encoder stuck. */
    sim.same_enc = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ENC_STUCK);
    check_safe_stop_cmd2(&o, 0);

    /* Config not OK. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = false;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_CONFIG_NOT_OK);
    check_safe_stop_cmd2(&o, 0);

    /* No answer. */
    memset(&sim, 0, sizeof(sim));
    sim.silent = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_NO_RESPONSE);
    check_safe_stop_cmd2(&o, 0);

    /* Total limit. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, def);
    t.total_limit_ms = 3000;
    o = run_sim(&t, &sim, SIM_MS_SHORT);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_TOTAL_TIMEOUT);
    check_safe_stop_cmd2(&o, 0);

    /* Abort. */
    jiga_pop_init(&t, def);
    jiga_pop_start(&t, 0);
    jiga_pop_abort(&t, 10, &o);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ABORTED);
    check_safe_stop_cmd2(&o, 0);
}

/* ---------------- jiga_pop (Agility SP) ---------------- */

static void test_sp(void)
{
    jiga_pop_t t;
    jiga_out_t o;
    sim_t sim;
    const jiga_pop_def_t *def = jiga_pop_def_for(JIGA_TEST_SP);
    uint32_t sum = 0;

    CHECK(def != NULL && def->cycle_count == 11 && def->final_count == 2 && def->cycles == 3);
    CHECK(def->stop_cmd2 == 0);
    for (unsigned i = 0; def != NULL && i < def->cycle_count; i++)
    {
        sum += def->cycle[i].hold_u;
        CHECK(def->cycle[i].check == JIGA_CHK_NONE);
        CHECK(def->cycle[i].cmd2 == 0);
    }
    CHECK(sum == 10100);
    CHECK(def->final[0].cmd1 == 7 && def->final[0].hold_u == 50 && def->final[0].check == JIGA_CHK_NONE);
    CHECK(def->final[1].cmd1 == 6 && def->final[1].hold_u == 100 && def->final[1].check == JIGA_CHK_OK);
    jiga_pop_init(&t, def);
    CHECK(t.total_limit_ms == (3 * 10100 + 150) * JIGA_MS_PER_U + JIGA_TOTAL_MARGIN_MS);

    /* First request is CMD1 11, CMD2 0, no stop sequence. */
    jiga_pop_start(&t, 0);
    jiga_pop_poll(&t, 0, &o);
    CHECK(o.state == JIGA_RUN_RUNNING && o.req.cmd1 == 11 && o.req.cmd2 == 0 && o.stop_len == 0);

    /* Full pass. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_LONG);
    CHECK(o.state == JIGA_RUN_PASS && o.reason == JIGA_FAIL_NONE);
    check_safe_stop_cmd2(&o, 0);

    /* A stuck encoder never fails the run. */
    sim.same_enc = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_LONG);
    CHECK(o.state == JIGA_RUN_PASS && o.reason == JIGA_FAIL_NONE);
    check_safe_stop_cmd2(&o, 0);

    /* Final config not OK. */
    sim.same_enc = false;
    sim.ok = false;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_LONG);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_CONFIG_NOT_OK);
    check_safe_stop_cmd2(&o, 0);

    /* No answer. */
    memset(&sim, 0, sizeof(sim));
    sim.silent = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, SIM_MS_LONG);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_NO_RESPONSE);
    check_safe_stop_cmd2(&o, 0);

    /* Abort. */
    jiga_pop_init(&t, def);
    jiga_pop_start(&t, 0);
    jiga_pop_abort(&t, 10, &o);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ABORTED);
    check_safe_stop_cmd2(&o, 0);
}

/* ---------------- jiga_triflex (Full Range) ---------------- */

/* Simulated product: position in counts driven by the received command. Side A reports the
 * position, side B reports 65536 - position. Home is 30. Rates are chosen so that at the end
 * of each 254 ms row the position is START 70, STOP 800, RETURN 560, END 30 (set 10). */
typedef struct
{
    double pos;
    bool side_b;
    bool silent; /* never answers */
    bool freeze; /* encoder stays at home whatever the command */
    bool wiggle; /* encoder toggles by one count on every response, never reaches a window */
    double scale; /* speed factor, 1.0 = nominal */
    uint32_t flip_at_ms; /* 0 = never; at this time (since start) the side flips */
    uint32_t resp_count;
    uint8_t stall_cmd; /* the encoder does not move while this command is sent, 0 = never */
    bool set20; /* command set 20: the HIGHsp bit is the reverse direction, 0x0C is the fast forward */
    uint8_t id; /* request id, 0 = 'C' */
    uint8_t resp_id; /* response id, 0 = same as id */
    uint8_t resp_len; /* response length, 0 = 17 */
    uint8_t flip_state; /* cycle flip test: 0 = idle, 1 = on the other side in cycle 2, 2 = back */
    bool cycle_flip; /* side flips when cycle 2 starts and flips back at its fast forward row */
} tf_sim_t;

typedef struct
{
    jiga_run_t state;
    jiga_fail_t reason;
    jiga_out_t out;
    uint32_t end_ms;
    uint32_t first_motor_ms; /* first request with a motor bit, 0 when none */
    uint32_t first_resp_ms;
    bool bad_cmd; /* a request outside the set, or with the wrong id */
    bool stop_ok;
} tf_result_t;

static bool tf_cmd_valid(uint8_t cmd, bool set20)
{
    if (set20)
    {
        return cmd == 0x00 || cmd == 0x04 || cmd == 0x0C || cmd == 0x10 || cmd == 0x18;
    }
    return cmd == 0x00 || cmd == 0x04 || cmd == 0x14 || cmd == 0x08 || cmd == 0x18;
}

static double tf_rate(uint8_t cmd, bool set20)
{
    if (set20)
    {
        switch (cmd)
        {
        case 0x04:
            return 40.0 / 254.0;
        case 0x0C:
            return 730.0 / 254.0;
        case 0x10:
            return -240.0 / 254.0;
        case 0x18:
            return -530.0 / 254.0;
        default:
            return 0.0;
        }
    }
    switch (cmd)
    {
    case 0x04:
        return 40.0 / 254.0;
    case 0x14:
        return 730.0 / 254.0;
    case 0x08:
        return -240.0 / 254.0;
    case 0x18:
        return -530.0 / 254.0;
    default:
        return 0.0;
    }
}

/* Runs the stepper against the sim in 1 ms ticks; the product answers every 10 ms. */
static void tf_run(tf_sim_t *sim, jiga_triflex_t *t, uint32_t max_ms, uint32_t abort_at_ms, tf_result_t *res)
{
    jiga_parser_t p;
    jiga_response_t resp;
    uint8_t buf[JIGA_MAX_FRAME];
    uint32_t t0 = 1000;
    uint32_t now;
    uint8_t cmd = 0;

    memset(res, 0, sizeof(*res));
    jiga_wire_parser_init(&p, JIGA_FAMILY_TRIFLEX);
    jiga_triflex_start(t, t0);
    for (now = t0 + 1; now <= t0 + max_ms; now++)
    {
        jiga_out_t out;

        if (sim->stall_cmd == 0 || cmd != sim->stall_cmd)
        {
            sim->pos += tf_rate(cmd, sim->set20) * sim->scale;
        }
        if (sim->pos < 30.0)
        {
            sim->pos = 30.0;
        }
        if (sim->flip_at_ms != 0 && now - t0 == sim->flip_at_ms)
        {
            sim->side_b = !sim->side_b;
        }
        if (!sim->silent && (now - t0) % 10 == 0)
        {
            uint16_t enc = (uint16_t)(sim->freeze ? 30.0 : sim->pos);
            size_t n;

            if (sim->wiggle)
            {
                enc = (uint16_t)(30 + (sim->resp_count & 1));
            }
            sim->resp_count++;
            if (sim->side_b)
            {
                enc = (uint16_t)(65536 - enc);
            }
            n = tf_resp(buf, sim->resp_len ? sim->resp_len : 17,
                        sim->resp_id ? sim->resp_id : (sim->id ? sim->id : 'C'), enc);
            for (size_t i = 0; i < n; i++)
            {
                if (jiga_wire_parser_feed(&p, buf[i], &resp))
                {
                    if (res->first_resp_ms == 0)
                    {
                        res->first_resp_ms = now;
                    }
                    jiga_triflex_on_response(t, &resp, now);
                }
            }
        }
        if (abort_at_ms != 0 && now - t0 == abort_at_ms)
        {
            jiga_triflex_abort(t, now, &out);
        }
        else
        {
            jiga_triflex_poll(t, now, &out);
        }
        res->out = out;
        if (out.state != JIGA_RUN_RUNNING)
        {
            break;
        }
        cmd = out.req.cmd1;
        if (sim->cycle_flip && out.cycle == 1)
        {
            if (sim->flip_state == 0)
            {
                sim->side_b = !sim->side_b; /* cycle 2 starts on the other side: START marks it */
                sim->flip_state = 1;
            }
            else if (sim->flip_state == 1 && (cmd == 0x14 || (sim->set20 && cmd == 0x0C)))
            {
                sim->side_b = !sim->side_b; /* back before STOP is checked */
                sim->flip_state = 2;
            }
        }
        if (out.req.id != (sim->id ? sim->id : 'C') || !tf_cmd_valid(cmd, sim->set20))
        {
            res->bad_cmd = true;
        }
        if (cmd != 0 && res->first_motor_ms == 0)
        {
            res->first_motor_ms = now;
        }
    }
    res->state = res->out.state;
    res->reason = res->out.reason;
    res->end_ms = now - t0;
    res->stop_ok = res->out.state != JIGA_RUN_RUNNING && res->out.stop_len == 1 &&
                   res->out.stop[0].id == (sim->id ? sim->id : 'C') && res->out.stop[0].cmd1 == 0 && res->out.family == JIGA_FAMILY_TRIFLEX;
}

static void tf_sim_init(tf_sim_t *sim, bool side_b)
{
    memset(sim, 0, sizeof(*sim));
    sim->pos = 30.0;
    sim->side_b = side_b;
    sim->scale = 1.0 / JIGA_MS_PER_U; /* rates are per 254 ms hold; a hold is 254 * JIGA_MS_PER_U ms */
}

static void test_triflex(void)
{
    const jiga_triflex_def_t *def = jiga_triflex_def_for(JIGA_TEST_FULL_RANGE);
    jiga_triflex_t t;
    tf_sim_t sim;
    tf_result_t res;

    CHECK(def != NULL && def->id == 'C' && def->count == 7 && def->cycles == 3);
    CHECK(jiga_triflex_def_for(JIGA_TEST_LEGERO) == NULL);
    CHECK(jiga_triflex_def_for(JIGA_TEST_STUB) == NULL);
    CHECK(jiga_triflex_def_for(JIGA_TEST_NONE) == NULL);
    CHECK(jiga_triflex_def_for(JIGA_TEST_FACILITY) != NULL);
    CHECK(jiga_pop_def_for(JIGA_TEST_FULL_RANGE) == NULL);

    /* Pass on side A and on side B. */
    for (int side = 0; side < 2; side++)
    {
        tf_sim_init(&sim, side == 1);
        jiga_triflex_init(&t, def);
        tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
        CHECK(res.state == JIGA_RUN_PASS && res.reason == JIGA_FAIL_NONE);
        CHECK(res.stop_ok);
        CHECK(!res.bad_cmd);
        CHECK(res.out.cycle == 3);
        /* No motor bit before the ready time after the first response. */
        CHECK(res.first_resp_ms != 0 && res.first_motor_ms >= res.first_resp_ms + JIGA_TRIFLEX_READY_MS);
        /* 3 cycles of 7 rows of 254 ms plus the ready phase: a plausible duration. */
        CHECK(res.end_ms >= JIGA_TRIFLEX_READY_MS + 3 * 7 * 254 * JIGA_MS_PER_U &&
              res.end_ms < JIGA_TRIFLEX_READY_MS + 3 * 7 * 300 * JIGA_MS_PER_U);
    }

    /* Encoder frozen with the motor commanded: watchdog after 5 s. */
    tf_sim_init(&sim, false);
    sim.freeze = true;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_ENC_NO_PULSE && res.stop_ok);
    CHECK(res.end_ms >= JIGA_TRIFLEX_READY_MS + JIGA_TRIFLEX_ENC_STALL_MS &&
          res.end_ms < JIGA_TRIFLEX_READY_MS + JIGA_TRIFLEX_ENC_STALL_MS + 500);

    /* Encoder changes but never reaches the START window. */
    tf_sim_init(&sim, false);
    sim.wiggle = true;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_WINDOW_TIMEOUT && res.stop_ok);
    CHECK(res.end_ms >= JIGA_TRIFLEX_READY_MS + JIGA_TRIFLEX_HOLD_U * JIGA_MS_PER_U + JIGA_TRIFLEX_WINDOW_TIMEOUT_MS);
    CHECK(res.end_ms < JIGA_TRIFLEX_READY_MS + JIGA_TRIFLEX_HOLD_U * JIGA_MS_PER_U + JIGA_TRIFLEX_WINDOW_TIMEOUT_MS + 500);

    /* The side flips after START was marked on the other side: STOP does not accept it. */
    tf_sim_init(&sim, false);
    sim.flip_at_ms = JIGA_TRIFLEX_READY_MS + 300 * JIGA_MS_PER_U;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.stop_ok);

    /* Side marks are per cycle: cycle 1 runs on side A, cycle 2 starts on side B (START marks B)
     * and the product is back on side A when STOP is checked. A stale side A mark from cycle 1
     * would accept it. Fails when the reset in advance() is removed. */
    tf_sim_init(&sim, false);
    sim.cycle_flip = true;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(sim.flip_state == 2);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_WINDOW_TIMEOUT && res.stop_ok);
    CHECK(res.out.cycle == 1);

    /* Silent product: no response. */
    tf_sim_init(&sim, false);
    sim.silent = true;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_NO_RESPONSE && res.stop_ok);
    CHECK(res.end_ms >= JIGA_TRIFLEX_RESP_TIMEOUT_MS && res.end_ms < JIGA_TRIFLEX_RESP_TIMEOUT_MS + 50);
    CHECK(res.first_motor_ms == 0);

    /* Abort mid-run, in the ready phase and in a row. */
    tf_sim_init(&sim, false);
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 1000, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_ABORTED && res.stop_ok && res.first_motor_ms == 0);
    tf_sim_init(&sim, true);
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 3000, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_ABORTED && res.stop_ok && res.first_motor_ms != 0);

    /* Total limit override. */
    tf_sim_init(&sim, false);
    jiga_triflex_init(&t, def);
    t.total_limit_ms = 3000;
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_TOTAL_TIMEOUT && res.stop_ok);
    CHECK(res.end_ms >= 3000 && res.end_ms < 3050);

    /* Computed total limit is above the nominal duration and finite. */
    jiga_triflex_init(&t, def);
    CHECK(t.total_limit_ms > JIGA_TRIFLEX_READY_MS + 3 * 7 * 254 * JIGA_MS_PER_U + JIGA_TOTAL_MARGIN_MS);

    /* Restart after a run resets the state but keeps overrides. */
    tf_sim_init(&sim, false);
    jiga_triflex_init(&t, def);
    t.resp_timeout_ms = 500;
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_PASS && t.resp_timeout_ms == 500);

    /* Responses of another family are ignored, and none are taken after the end. */
    {
        jiga_response_t bad;
        jiga_out_t out;

        memset(&bad, 0, sizeof(bad));
        bad.family = JIGA_FAMILY_POP;
        jiga_triflex_init(&t, def);
        jiga_triflex_start(&t, 0);
        jiga_triflex_on_response(&t, &bad, 10);
        CHECK(!t.ready_seen);
        jiga_triflex_poll(&t, 5000, &out);
        CHECK(out.state == JIGA_RUN_FAIL && out.reason == JIGA_FAIL_NO_RESPONSE);
        CHECK(out.stop_len == 1 && out.stop[0].cmd1 == 0);
    }
    CHECK(jiga_fail_str(JIGA_FAIL_ENC_NO_PULSE)[0] != '\0');
    CHECK(strcmp(jiga_fail_str(JIGA_FAIL_WINDOW_TIMEOUT), "encoder nao atingiu a janela de posicao esperada a tempo") == 0);
}
/* Connect: id 'C', set 20 (banner path of the original). */
static void test_triflex_connect(void)
{
    static const uint8_t rows[7] = { 0x04, 0x0C, 0x00, 0x10, 0x18, 0x00, 0x00 };
    const jiga_triflex_def_t *def = jiga_triflex_def_for(JIGA_TEST_CONNECT);
    jiga_triflex_t t;
    tf_sim_t sim;
    tf_result_t res;

    CHECK(def != NULL && def->id == 'C' && def->count == 7 && def->cycles == 3);
    for (unsigned i = 0; def != NULL && i < 7; i++)
    {
        CHECK(def->steps[i].cmd == rows[i]);
    }
    CHECK(def != jiga_triflex_def_for(JIGA_TEST_FULL_RANGE));

    for (int side = 0; side < 2; side++)
    {
        tf_sim_init(&sim, side == 1);
        sim.set20 = true;
        jiga_triflex_init(&t, def);
        tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
        CHECK(res.state == JIGA_RUN_PASS && res.reason == JIGA_FAIL_NONE);
        CHECK(res.stop_ok && !res.bad_cmd && res.out.cycle == 3);
        CHECK(res.first_resp_ms != 0 && res.first_motor_ms >= res.first_resp_ms + JIGA_TRIFLEX_READY_MS);
    }

    /* Encoder frozen: the watchdog catches it in the first moving row. */
    tf_sim_init(&sim, false);
    sim.set20 = true;
    sim.freeze = true;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_ENC_NO_PULSE && res.stop_ok);

    /* Stall in the HIGHsp-only reverse row (0x10): the Prog counts it as motor. */
    CHECK(def->steps[3].cmd == 0x10 && def->steps[3].moving);
    tf_sim_init(&sim, false);
    sim.set20 = true;
    sim.stall_cmd = 0x10;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_ENC_NO_PULSE && res.stop_ok);
}

/* Facility and Facility Axis: id 'L', set 20, 17 and 19 byte responses. */
static void test_triflex_facility(void)
{
    static const uint8_t rows[7] = { 0x04, 0x0C, 0x00, 0x10, 0x18, 0x00, 0x00 };
    static const uint8_t lens[2] = { 17, 19 };
    const jiga_triflex_def_t *def = jiga_triflex_def_for(JIGA_TEST_FACILITY);
    jiga_triflex_t t;
    tf_sim_t sim;
    tf_result_t res;

    CHECK(def != NULL && def->id == 'L' && def->count == 7 && def->cycles == 3);
    for (unsigned i = 0; def != NULL && i < 7; i++)
    {
        CHECK(def->steps[i].cmd == rows[i]);
    }
    CHECK(def != jiga_triflex_def_for(JIGA_TEST_CONNECT));

    for (int li = 0; li < 2; li++)
    {
        for (int side = 0; side < 2; side++)
        {
            tf_sim_init(&sim, side == 1);
            sim.set20 = true;
            sim.id = 'L';
            sim.resp_len = lens[li];
            jiga_triflex_init(&t, def);
            tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
            CHECK(res.state == JIGA_RUN_PASS && res.reason == JIGA_FAIL_NONE);
            CHECK(res.stop_ok && !res.bad_cmd && res.out.cycle == 3);
            CHECK(res.out.stop[0].id == 'L');
            CHECK(res.first_resp_ms != 0 && res.first_motor_ms >= res.first_resp_ms + JIGA_TRIFLEX_READY_MS);
        }
    }

    /* A Facility Axis that answers with id 'P' (J13) still drives the test, requests keep 'L'. */
    tf_sim_init(&sim, false);
    sim.set20 = true;
    sim.id = 'L';
    sim.resp_id = 'P';
    sim.resp_len = 19;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_PASS && res.stop_ok && !res.bad_cmd);

    /* Encoder frozen: watchdog. */
    tf_sim_init(&sim, false);
    sim.set20 = true;
    sim.id = 'L';
    sim.freeze = true;
    jiga_triflex_init(&t, def);
    tf_run(&sim, &t, SIM_MS_SHORT, 0, &res);
    CHECK(res.state == JIGA_RUN_FAIL && res.reason == JIGA_FAIL_ENC_NO_PULSE && res.stop_ok);
}
/* ---------------- jiga_models ---------------- */

static void test_models(void)
{
    jiga_selection_t s;

    /* Table 1. */
    CHECK(jiga_models_from_popup("AGILITY LEGERO  V2.3") == JIGA_MODEL_LEGERO_V2);
    CHECK(jiga_models_from_popup("AGILITY LEGERO  V2.6") == JIGA_MODEL_LEGERO_V2);
    CHECK(jiga_models_from_popup("  agility   legero v2.5  ") == JIGA_MODEL_LEGERO_V2);
    CHECK(jiga_models_from_popup("xx\x01 AGILITY LEGERO  V2.4") == JIGA_MODEL_LEGERO_V2);
    CHECK(jiga_models_from_popup("AGILITY LEGERO  V2.") == JIGA_MODEL_LEGERO_V2); /* truncated */
    CHECK(jiga_models_from_popup("AGILITY LEGERO") == JIGA_MODEL_LEGERO_V2);
    CHECK(jiga_models_from_popup("AGILITY ") == JIGA_MODEL_UNKNOWN); /* ambiguous */
    CHECK(jiga_models_from_popup("AGILITY LEGERO  V2.7") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("TRIFLEX CONNECT v2.34") == JIGA_MODEL_CONNECT);
    CHECK(jiga_models_from_popup("TRIFLEX FULL RANGE V3.14") == JIGA_MODEL_FULL_RANGE);
    CHECK(jiga_models_from_popup("STriflex Facility Axis") == JIGA_MODEL_FACILITY_AXIS);
    CHECK(jiga_models_from_popup("TRIFLEX FACILITY AXIS V1.0") == JIGA_MODEL_FACILITY_AXIS);
    CHECK(jiga_models_from_popup("TRIFLEX FACILITY") == JIGA_MODEL_FACILITY); /* cut banner */
    CHECK(jiga_models_from_popup("STriflex Facility V1.0") == JIGA_MODEL_FACILITY);
    CHECK(jiga_models_from_popup("TRIFLEX FACILITY A") == JIGA_MODEL_FACILITY); /* cut Axis banner: same test */
    CHECK(jiga_models_from_popup("TRIFLEX FACIL") == JIGA_MODEL_UNKNOWN); /* ambiguous */
    CHECK(jiga_models_from_popup("AGILITY CANCELA V1.5") == JIGA_MODEL_CANCELA_V1);
    CHECK(jiga_models_from_popup("") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup(NULL) == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("HELLO WORLD") == JIGA_MODEL_UNKNOWN);

    /* Hibrida V1.4-V1.7 and Axis V1.0-V1.2, one explicit key per version. */
    CHECK(jiga_models_from_popup("AGILITY HIBRIDA V1.4") == JIGA_MODEL_AGILITY_HIBRIDA);
    CHECK(jiga_models_from_popup("AGILITY HIBRIDA V1.7") == JIGA_MODEL_AGILITY_HIBRIDA);
    CHECK(jiga_models_from_popup("AGILITY HIBRIDA V1.3") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY HIBRIDA V1.8") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY HIBRIDA V1.") == JIGA_MODEL_AGILITY_HIBRIDA); /* truncated */
    CHECK(jiga_models_from_popup("AGILITY  AXIS   V1.0") == JIGA_MODEL_AGILITY_AXIS);
    CHECK(jiga_models_from_popup("AGILITY AXIS V1.1") == JIGA_MODEL_AGILITY_AXIS);
    CHECK(jiga_models_from_popup("AGILITY AXIS V1.2") == JIGA_MODEL_AGILITY_AXIS);
    CHECK(jiga_models_from_popup("AGILITY AXIS V1.3") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY AXIS V1.") == JIGA_MODEL_AGILITY_AXIS); /* truncated */

    /* Table 2. */
    CHECK(jiga_models_from_produto("12346") == JIGA_MODEL_LEGERO_V2);
    CHECK(jiga_models_from_produto(" 12346 ") == JIGA_MODEL_LEGERO_V2);
    CHECK(jiga_models_from_produto("12399") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_produto("") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_produto(NULL) == JIGA_MODEL_UNKNOWN);

    /* Selection, check enabled. */
    jiga_models_select_ex("AGILITY LEGERO  V2.4", "12346", true, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_LEGERO && s.family == JIGA_FAMILY_POP);
    CHECK(s.msg[0] == '\0');

    jiga_models_select_ex("TRIFLEX CONNECT v2.34", "12346", true, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_MISMATCH);
    CHECK(strcmp(s.msg, "produto 12346 espera o modelo LEGERO_V2, central mostra "
                        "\"TRIFLEX CONNECT v2.34\" (CONNECT)") == 0);

    jiga_models_select_ex("AGILITY LEGERO  V2.4", "12399", true, &s);
    CHECK(s.status == JIGA_SEL_NOTE_UNLISTED && s.test == JIGA_TEST_LEGERO);
    CHECK(strcmp(s.msg, "produto 12399 fora da tabela, teste escolhido somente pelo pop-up") == 0);

    jiga_models_select_ex("AGILITY LEGERO  V2.4", "", true, &s);
    CHECK(s.status == JIGA_SEL_OK);
    jiga_models_select_ex("AGILITY LEGERO  V2.4", NULL, true, &s);
    CHECK(s.status == JIGA_SEL_OK);

    /* Unknown pop-up refuses regardless of the check. */
    jiga_models_select_ex("garbage", "12346", true, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_POPUP_UNKNOWN);
    jiga_models_select_ex("garbage", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_POPUP_UNKNOWN);

    /* Check disabled: produto ignored, mismatch and unlisted are silent. */
    jiga_models_select_ex("AGILITY LEGERO  V2.4", "99999", false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.msg[0] == '\0');
    jiga_models_select_ex("TRIFLEX FACILITY V1.0", "12346", false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.msg[0] == '\0');
    CHECK(s.model == JIGA_MODEL_FACILITY && s.family == JIGA_FAMILY_TRIFLEX);

    /* Hibrida and Axis select a runnable Pop test. */
    jiga_models_select_ex("AGILITY HIBRIDA V1.5", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_HIBRIDA_AXIS && s.family == JIGA_FAMILY_POP);
    CHECK(s.model == JIGA_MODEL_AGILITY_HIBRIDA);
    jiga_models_select_ex("AGILITY AXIS V1.2", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_HIBRIDA_AXIS && s.model == JIGA_MODEL_AGILITY_AXIS);
    jiga_models_select_ex("AGILITY AXIS V1.3", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_POPUP_UNKNOWN);

    /* SP V1.0-V1.3 select a runnable Pop test, other versions stay refused. */
    jiga_models_select_ex("AGILITY SP      V1.0", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_SP && s.model == JIGA_MODEL_AGILITY_SP);
    jiga_models_select_ex("AGILITY SP V1.3", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_SP);
    jiga_models_select_ex("AGILITY SP V1.4", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_POPUP_UNKNOWN);

    /* Cancela V1.3-V1.6: recognised, refused with the stub message, never runnable. */
    jiga_models_select_ex("AGILITY CANCELA V1.3", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_NO_TEST && s.test == JIGA_TEST_STUB);
    CHECK(s.model == JIGA_MODEL_CANCELA_V1 && s.family == JIGA_FAMILY_POP);
    CHECK(strcmp(s.msg, "modelo CANCELA_V1: teste da jiga ainda nao implementado (stub)") == 0);
    jiga_models_select_ex("AGILITY CANCELA V1.6", "12346", false, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_NO_TEST && s.test == JIGA_TEST_STUB);
    CHECK(jiga_models_from_popup("AGILITY CANCELA V1.2") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY CANCELA V1.7") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY CANCELA V1.") == JIGA_MODEL_CANCELA_V1); /* truncated */
    /* The stub has no stepper, so jiga_link_supports() is false and no run starts. */
    CHECK(jiga_pop_def_for(JIGA_TEST_STUB) == NULL);
    /* Full Range and Connect, Facility and Facility Axis select a runnable Triflex test. */
    jiga_models_select_ex("TRIFLEX FULL RANGE V3.14", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_FULL_RANGE);
    CHECK(s.model == JIGA_MODEL_FULL_RANGE && s.family == JIGA_FAMILY_TRIFLEX);
    CHECK(jiga_triflex_def_for(s.test) != NULL);
    jiga_models_select_ex("TRIFLEX CONNECT v2.34", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_CONNECT);
    CHECK(s.model == JIGA_MODEL_CONNECT && s.family == JIGA_FAMILY_TRIFLEX);
    CHECK(jiga_triflex_def_for(s.test) != NULL);
    jiga_models_select_ex("TRIFLEX FACILITY V1.0", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_FACILITY && s.model == JIGA_MODEL_FACILITY);
    CHECK(jiga_triflex_def_for(s.test) != NULL);
    jiga_models_select_ex("STriflex Facility Axis", NULL, false, &s);
    CHECK(s.status == JIGA_SEL_OK && s.test == JIGA_TEST_FACILITY && s.model == JIGA_MODEL_FACILITY_AXIS);
    CHECK(s.family == JIGA_FAMILY_TRIFLEX && jiga_triflex_def_for(s.test) != NULL);
    CHECK(strcmp(jiga_model_name(JIGA_MODEL_FACILITY_AXIS), "FACILITY_AXIS") == 0);
    /* Pop-up keys end at a word boundary: a longer version does not match a shorter key. */
    CHECK(jiga_models_from_popup("AGILITY SP V1.1") == JIGA_MODEL_AGILITY_SP);
    CHECK(jiga_models_from_popup("AGILITY SP V1.10") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY SP V1.1 X") == JIGA_MODEL_AGILITY_SP);
    CHECK(jiga_models_from_popup("AGILITY LEGERO V2.34") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY HIBRIDA V1.45") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("TRIFLEX CONNECTX") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("TRIFLEX FACILITYX") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("TRIFLEX FACILITY AXISX") == JIGA_MODEL_FACILITY); /* Axis key fails, Facility key matches before a space */
    CHECK(jiga_models_from_popup("AGILITY SP V1.") == JIGA_MODEL_AGILITY_SP); /* cut banner still resolves */
    CHECK(jiga_models_from_popup("AGILITY SP V1.1 ") == JIGA_MODEL_AGILITY_SP);

    /* Produto check compares tests when the models are in one family and run one test. */
    CHECK(jiga_models_from_produto("12347") == JIGA_MODEL_AGILITY_HIBRIDA);
    CHECK(jiga_models_from_produto("12348") == JIGA_MODEL_FACILITY_AXIS);
    jiga_models_select_ex("AGILITY AXIS V1.1", "12347", true, &s); /* Hibrida produto, Axis pop-up */
    CHECK(s.status == JIGA_SEL_OK && s.model == JIGA_MODEL_AGILITY_AXIS && s.test == JIGA_TEST_HIBRIDA_AXIS);
    CHECK(s.msg[0] == '\0');
    jiga_models_select_ex("AGILITY HIBRIDA V1.5", "12347", true, &s);
    CHECK(s.status == JIGA_SEL_OK && s.model == JIGA_MODEL_AGILITY_HIBRIDA);
    jiga_models_select_ex("TRIFLEX FACILITY V1.0", "12348", true, &s); /* Facility Axis produto, Facility pop-up */
    CHECK(s.status == JIGA_SEL_OK && s.model == JIGA_MODEL_FACILITY && s.test == JIGA_TEST_FACILITY);
    jiga_models_select_ex("TRIFLEX FACILITY AXIS", "12348", true, &s);
    CHECK(s.status == JIGA_SEL_OK && s.model == JIGA_MODEL_FACILITY_AXIS);
    /* Different tests still refuse, in the same family and across families. */
    jiga_models_select_ex("AGILITY SP V1.1", "12347", true, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_MISMATCH);
    CHECK(strcmp(s.msg, "produto 12347 espera o modelo AGILITY_HIBRIDA, central mostra "
                        "\"AGILITY SP V1.1\" (AGILITY_SP)") == 0);
    jiga_models_select_ex("TRIFLEX CONNECT V2.0", "12348", true, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_MISMATCH);
    jiga_models_select_ex("AGILITY AXIS V1.1", "12348", true, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_MISMATCH);
    /* Check disabled: never refused. */
    jiga_models_select_ex("AGILITY SP V1.1", "12347", false, &s);
    CHECK(s.status == JIGA_SEL_OK);

    /* Default wrapper follows the compile-time define. */
    jiga_models_select("TRIFLEX FACILITY V1.0", "12346", &s);
    CHECK(s.status == (JIGA_PRODUTO_CHECK_ENABLED ? JIGA_SEL_REFUSE_MISMATCH : JIGA_SEL_OK));
}

int main(void)
{
    test_wire();
    test_triflex_wire();
    test_legero();
    test_hibrida_axis();
    test_sp();
    test_triflex();
    test_triflex_connect();
    test_triflex_facility();
    test_models();
    printf("%d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
