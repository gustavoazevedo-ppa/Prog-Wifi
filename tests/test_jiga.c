/* Host unit tests for jiga_wire, jiga_pop and jiga_models. See tests/run_host_tests.ps1. */

#include <stdio.h>
#include <string.h>

#include "jiga_pop.h"
#include "jiga_run.h"
#include "jiga_models.h"
#include "jiga_wire.h"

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
    o = run_sim(&t, &sim, 60000);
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
    o = run_sim(&t, &sim, 60000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ENC_STUCK);
    check_safe_stop(&o);

    /* Final config not answered with OK. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = false;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    o = run_sim(&t, &sim, 60000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_CONFIG_NOT_OK);
    check_safe_stop(&o);

    /* Response timeout, no answer at all. */
    memset(&sim, 0, sizeof(sim));
    sim.silent = true;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    o = run_sim(&t, &sim, 60000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_NO_RESPONSE);
    check_safe_stop(&o);

    /* Total time limit: product answers but the limit is short. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, jiga_pop_def_for(JIGA_TEST_LEGERO));
    t.total_limit_ms = 3000;
    o = run_sim(&t, &sim, 60000);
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
    o = run_sim(&t, &sim, 60000);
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
    o = run_sim(&t, &sim, 60000);
    CHECK(o.state == JIGA_RUN_PASS && o.reason == JIGA_FAIL_NONE);
    check_safe_stop_cmd2(&o, 0);

    /* Encoder stuck. */
    sim.same_enc = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, 60000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ENC_STUCK);
    check_safe_stop_cmd2(&o, 0);

    /* Config not OK. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = false;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, 60000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_CONFIG_NOT_OK);
    check_safe_stop_cmd2(&o, 0);

    /* No answer. */
    memset(&sim, 0, sizeof(sim));
    sim.silent = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, 60000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_NO_RESPONSE);
    check_safe_stop_cmd2(&o, 0);

    /* Total limit. */
    memset(&sim, 0, sizeof(sim));
    sim.ok = true;
    sim.answer_every_ms = 5;
    jiga_pop_init(&t, def);
    t.total_limit_ms = 3000;
    o = run_sim(&t, &sim, 60000);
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
    o = run_sim(&t, &sim, 100000);
    CHECK(o.state == JIGA_RUN_PASS && o.reason == JIGA_FAIL_NONE);
    check_safe_stop_cmd2(&o, 0);

    /* A stuck encoder never fails the run. */
    sim.same_enc = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, 100000);
    CHECK(o.state == JIGA_RUN_PASS && o.reason == JIGA_FAIL_NONE);
    check_safe_stop_cmd2(&o, 0);

    /* Final config not OK. */
    sim.same_enc = false;
    sim.ok = false;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, 100000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_CONFIG_NOT_OK);
    check_safe_stop_cmd2(&o, 0);

    /* No answer. */
    memset(&sim, 0, sizeof(sim));
    sim.silent = true;
    jiga_pop_init(&t, def);
    o = run_sim(&t, &sim, 100000);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_NO_RESPONSE);
    check_safe_stop_cmd2(&o, 0);

    /* Abort. */
    jiga_pop_init(&t, def);
    jiga_pop_start(&t, 0);
    jiga_pop_abort(&t, 10, &o);
    CHECK(o.state == JIGA_RUN_FAIL && o.reason == JIGA_FAIL_ABORTED);
    check_safe_stop_cmd2(&o, 0);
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
    CHECK(jiga_models_from_popup("STriflex Facility Axis") == JIGA_MODEL_FACILITY);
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
    CHECK(strcmp(s.msg, "produto 12346 expects model LEGERO_V2, central shows "
                        "\"TRIFLEX CONNECT v2.34\" (CONNECT)") == 0);

    jiga_models_select_ex("AGILITY LEGERO  V2.4", "12399", true, &s);
    CHECK(s.status == JIGA_SEL_NOTE_UNLISTED && s.test == JIGA_TEST_LEGERO);
    CHECK(strcmp(s.msg, "produto 12399 not in table, test chosen by pop-up only") == 0);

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
    jiga_models_select_ex("TRIFLEX CONNECT v2.34", "12346", false, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_NO_TEST); /* recognised, no test yet */
    CHECK(s.model == JIGA_MODEL_CONNECT && s.family == JIGA_FAMILY_TRIFLEX);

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
    CHECK(strcmp(s.msg, "model CANCELA_V1: jig test not implemented yet (stub)") == 0);
    jiga_models_select_ex("AGILITY CANCELA V1.6", "12346", false, &s);
    CHECK(s.status == JIGA_SEL_REFUSE_NO_TEST && s.test == JIGA_TEST_STUB);
    CHECK(jiga_models_from_popup("AGILITY CANCELA V1.2") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY CANCELA V1.7") == JIGA_MODEL_UNKNOWN);
    CHECK(jiga_models_from_popup("AGILITY CANCELA V1.") == JIGA_MODEL_CANCELA_V1); /* truncated */
    /* The stub has no stepper, so jiga_link_supports() is false and no run starts. */
    CHECK(jiga_pop_def_for(JIGA_TEST_STUB) == NULL);
    /* Default wrapper follows the compile-time define. */
    jiga_models_select("TRIFLEX CONNECT v2.34", "12346", &s);
    CHECK(s.status == (JIGA_PRODUTO_CHECK_ENABLED ? JIGA_SEL_REFUSE_MISMATCH : JIGA_SEL_REFUSE_NO_TEST));
}

int main(void)
{
    test_wire();
    test_triflex_wire();
    test_legero();
    test_hibrida_axis();
    test_sp();
    test_models();
    printf("%d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
