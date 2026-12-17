/* Host unit tests for ip_editor. See tests/run_host_tests.ps1. */
#include "ip_editor.h"
#include <stdio.h>
#include <string.h>

static int s_checks;
static int s_failed;
#define CHECK(cond)                                                \
    do {                                                           \
        s_checks++;                                                \
        if (!(cond)) {                                             \
            s_failed++;                                            \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                          \
    } while (0)

#define IP(a, b, c, d)                                                      \
    (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | \
     (uint32_t)(d))

static void test_roundtrip(void)
{
    ip_editor_t ed;
    char out[16];
    uint32_t vals[] = {IP(192, 168, 0, 2), 0, 0xFFFFFFFFu, IP(10, 0, 100, 7)};
    for (size_t i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
        ip_editor_set(&ed, vals[i]);
        CHECK(ed.pos == 0);
        CHECK(ip_editor_get(&ed) == vals[i]);
    }
    ip_editor_set(&ed, IP(192, 168, 0, 2));
    ip_editor_format(&ed, out);
    CHECK(strcmp(out, "192.168.000.002") == 0);
    ip_editor_set(&ed, 0);
    ip_editor_format(&ed, out);
    CHECK(strcmp(out, "000.000.000.000") == 0);
}

static void test_digit_col(void)
{
    ip_editor_t ed;
    ip_editor_set(&ed, 0);
    int expect[12] = {0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14};
    for (int i = 0; i < 12; i++) {
        ed.pos = (uint8_t)i;
        CHECK(ip_editor_digit_col(&ed) == expect[i]);
    }
}

static void test_up_down(void)
{
    ip_editor_t ed;
    ip_editor_set(&ed, 0);

  /* Units digit wraps over 0..9. */
    ed.pos = 2;
    ip_editor_down(&ed);
    CHECK(ed.d[2] == 9);
    ip_editor_up(&ed);
    CHECK(ed.d[2] == 0);

  /* Hundreds digit wraps over 0..2. */
    ed.pos = 0;
    ip_editor_up(&ed);
    ip_editor_up(&ed);
    CHECK(ed.d[0] == 2);
    ip_editor_up(&ed);
    CHECK(ed.d[0] == 0);
    ip_editor_down(&ed);
    CHECK(ed.d[0] == 2);

  /* Clamp: 2 hundreds with tens 9 -> 255. */
    ip_editor_set(&ed, IP(0, 0, 0, 90)); /* octet 3 = 090 */
    ed.pos = 9;
    ip_editor_up(&ed);
    CHECK(ip_editor_get(&ed) == 190);
    ip_editor_up(&ed);
    CHECK(ip_editor_get(&ed) == 255); /* 290 clamped */

  /* Raising the tens digit above 255 clamps the whole octet. */
    ip_editor_set(&ed, IP(0, 0, 0, 250));
    ed.pos = 10;
    ip_editor_up(&ed);
    CHECK(ip_editor_get(&ed) == 255);
    ed.pos = 11;
    ip_editor_up(&ed);
    CHECK(ip_editor_get(&ed) == 255);

  /* Other octets are left alone. */
    ip_editor_set(&ed, IP(10, 20, 30, 40));
    ed.pos = 0;
    ip_editor_up(&ed);
    CHECK(ip_editor_get(&ed) == IP(110, 20, 30, 40));
}

static void test_move(void)
{
    ip_editor_t ed;
    ip_editor_set(&ed, 0);
    CHECK(!ip_editor_prev(&ed));
    CHECK(ed.pos == 0);
    for (int i = 1; i < 12; i++) {
        CHECK(ip_editor_next(&ed));
        CHECK(ed.pos == i);
    }
    CHECK(!ip_editor_next(&ed));
    CHECK(ed.pos == 11);
    CHECK(ip_editor_prev(&ed));
    CHECK(ed.pos == 10);
}

int main(void)
{
    test_roundtrip();
    test_digit_col();
    test_up_down();
    test_move();
    printf("test_ip_editor: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed == 0 ? 0 : 1;
}
