/* Host unit tests for eth_netcfg. See tests/run_host_tests.ps1. */
#include <stdio.h>
#include <string.h>
#include "eth_netcfg.h"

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

#define IP(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

static eth_netcfg_t good(void)
{
    eth_netcfg_t c = {ETH_NETCFG_STATIC, IP(192, 168, 1, 50), IP(255, 255, 255, 0), IP(192, 168, 1, 1), IP(8, 8, 8, 8), 0};
    return c;
}

static void test_mask(void)
{
    for (int p = 8; p <= 30; p++)
    {
        uint32_t m = eth_netcfg_mask_from_prefix(p);
        CHECK(eth_netcfg_mask_valid(m));
        CHECK(eth_netcfg_prefix(m) == p);
    }
    CHECK(eth_netcfg_mask_from_prefix(24) == IP(255, 255, 255, 0));
    CHECK(!eth_netcfg_mask_valid(0));
    CHECK(!eth_netcfg_mask_valid(IP(255, 0, 255, 0)));
    CHECK(!eth_netcfg_mask_valid(eth_netcfg_mask_from_prefix(31)));
    CHECK(!eth_netcfg_mask_valid(eth_netcfg_mask_from_prefix(32)));
    CHECK(!eth_netcfg_mask_valid(eth_netcfg_mask_from_prefix(7)));
    CHECK(eth_netcfg_prefix(IP(255, 0, 255, 0)) == 0);
    CHECK(eth_netcfg_mask_from_prefix(0) == 0);
    CHECK(eth_netcfg_mask_from_prefix(33) == 0);
}

static void test_validate(void)
{
    eth_netcfg_t c = good();
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_OK);

    eth_netcfg_t d = {ETH_NETCFG_DHCP, 0, 0, 0, 0, 0};
    CHECK(eth_netcfg_validate(&d) == ETH_NETCFG_OK);
    d.ip = 1;
    CHECK(eth_netcfg_validate(&d) == ETH_NETCFG_OK);
    d.mode = 7;
    CHECK(eth_netcfg_validate(&d) == ETH_NETCFG_ERR_BAD_MODE);
    CHECK(eth_netcfg_validate(NULL) == ETH_NETCFG_ERR_BAD_MODE);

    /* IP rules */
    uint32_t bad_ips[] = {0, IP(127, 0, 0, 1), IP(224, 0, 0, 1), IP(239, 1, 1, 1), IP(240, 0, 0, 1),
                          IP(255, 255, 255, 255), IP(169, 254, 3, 4), IP(192, 168, 1, 0), IP(192, 168, 1, 255)};
    for (size_t i = 0; i < sizeof(bad_ips) / sizeof(bad_ips[0]); i++)
    {
        c = good();
        c.ip = bad_ips[i];
        c.gw = 0;
        CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_IP);
    }
    c = good();
    c.mask = IP(255, 255, 252, 0); /* /22: 192.168.1.255 is a host, 192.168.3.255 is broadcast */
    c.ip = IP(192, 168, 1, 255);
    c.gw = 0;
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_OK);
    c.ip = IP(192, 168, 3, 255);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_IP);

    /* Mask */
    c = good();
    c.mask = IP(255, 0, 255, 0);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_MASK);
    c.mask = eth_netcfg_mask_from_prefix(31);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_MASK);
    c.mask = 0;
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_MASK);

    /* Gateway */
    c = good();
    c.gw = 0;
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_OK);
    c.gw = IP(192, 168, 2, 1);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_GW);
    c.gw = c.ip;
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_GW);
    c.gw = IP(192, 168, 1, 0);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_GW);
    c.gw = IP(192, 168, 1, 255);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_GW);

    /* DNS */
    c = good();
    c.dns1 = 0;
    c.dns2 = IP(1, 1, 1, 1); /* dns2 without dns1 is accepted */
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_OK);
    c.dns1 = IP(127, 0, 0, 1);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_DNS1);
    c.dns1 = IP(8, 8, 8, 8);
    c.dns2 = IP(224, 0, 0, 251);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_DNS2);
    c.dns2 = IP(169, 254, 1, 1);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_DNS2);
    c.dns2 = IP(250, 1, 1, 1);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_ERR_BAD_DNS2);

    /* Error texts */
    for (int e = ETH_NETCFG_OK; e <= ETH_NETCFG_ERR_BAD_DNS2; e++)
    {
        CHECK(strlen(eth_netcfg_err_short((eth_netcfg_err_t)e)) <= 16);
        CHECK(strlen(eth_netcfg_err_text((eth_netcfg_err_t)e)) > 0);
    }
    CHECK(strcmp(eth_netcfg_err_short(ETH_NETCFG_ERR_BAD_GW), "BAD GATEWAY") == 0);
}

static void test_parse_format(void)
{
    uint32_t v = 99;
    CHECK(eth_netcfg_parse("192.168.0.2", &v) && v == IP(192, 168, 0, 2));
    CHECK(eth_netcfg_parse("0.0.0.0", &v) && v == 0);
    CHECK(eth_netcfg_parse("255.255.255.255", &v) && v == 0xFFFFFFFFu);
    CHECK(eth_netcfg_parse("01.002.003.004", &v) && v == IP(1, 2, 3, 4));

    v = 99;
    const char *bad[] = {"1.2.3", "256.1.1.1", "1.2.3.4.5", "", " 1.2.3.4", "1.2.3.4 ", "1..2.3", "a.b.c.d",
                         "1.2.3.", ".1.2.3", "0001.2.3.4", "1.2.3.-4"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
        CHECK(!eth_netcfg_parse(bad[i], &v));
        CHECK(v == 99);
    }
    CHECK(!eth_netcfg_parse(NULL, &v));

    char out[16];
    eth_netcfg_format(IP(192, 168, 0, 2), out);
    CHECK(strcmp(out, "192.168.0.2") == 0);
    eth_netcfg_format(0, out);
    CHECK(strcmp(out, "0.0.0.0") == 0);
    eth_netcfg_format(0xFFFFFFFFu, out);
    CHECK(strcmp(out, "255.255.255.255") == 0);
    eth_netcfg_format(IP(10, 100, 7, 255), out);
    CHECK(strcmp(out, "10.100.7.255") == 0);
}

static void test_overlap(void)
{
    eth_netcfg_t c = good();
    CHECK(eth_netcfg_overlaps(&c, IP(192, 168, 1, 77), IP(255, 255, 255, 0)));
    CHECK(!eth_netcfg_overlaps(&c, IP(192, 168, 2, 77), IP(255, 255, 255, 0)));
    CHECK(eth_netcfg_overlaps(&c, IP(192, 168, 0, 5), IP(255, 255, 0, 0))); /* wider Wi-Fi subnet */
    CHECK(!eth_netcfg_overlaps(&c, IP(169, 254, 1, 1), IP(255, 255, 0, 0)));
    CHECK(!eth_netcfg_overlaps(&c, 0, 0));
    CHECK(!eth_netcfg_overlaps(&c, IP(192, 168, 1, 77), 0));
    c.mode = ETH_NETCFG_DHCP;
    CHECK(!eth_netcfg_overlaps(&c, IP(192, 168, 1, 77), IP(255, 255, 255, 0)));
    CHECK(!eth_netcfg_overlaps(NULL, IP(192, 168, 1, 77), IP(255, 255, 255, 0)));
}

static void test_defaults(void)
{
    eth_netcfg_t c;
    eth_netcfg_defaults_for_static(&c, IP(192, 168, 1, 57), IP(255, 255, 255, 0));
    CHECK(c.mode == ETH_NETCFG_STATIC);
    CHECK(c.ip == IP(192, 168, 1, 57) && c.mask == IP(255, 255, 255, 0));
    CHECK(c.gw == IP(192, 168, 1, 1) && c.dns1 == c.gw && c.dns2 == 0);
    CHECK(eth_netcfg_validate(&c) == ETH_NETCFG_OK);

    eth_netcfg_defaults_for_static(&c, IP(169, 254, 7, 7), IP(255, 255, 0, 0));
    CHECK(c.ip == 0 && c.gw == 0 && c.dns1 == 0);
    CHECK(c.mask == IP(255, 255, 0, 0));

    eth_netcfg_defaults_for_static(&c, 0, 0);
    CHECK(c.ip == 0 && c.mask == IP(255, 255, 255, 0) && c.gw == 0 && c.dns1 == 0 && c.dns2 == 0);

    /* The gateway guess equals the IP: no gateway. */
    eth_netcfg_defaults_for_static(&c, IP(10, 0, 0, 1), IP(255, 255, 255, 0));
    CHECK(c.ip == IP(10, 0, 0, 1) && c.gw == 0 && c.dns1 == 0);

    /* Invalid current mask falls back to /24. */
    eth_netcfg_defaults_for_static(&c, IP(10, 0, 0, 9), IP(255, 0, 255, 0));
    CHECK(c.mask == IP(255, 255, 255, 0));
}

static void test_tag(void)
{
    CHECK(eth_netcfg_tag(ETH_NETCFG_DHCP, IP(192, 168, 1, 9)) == ETH_TAG_DHCP);
    CHECK(eth_netcfg_tag(ETH_NETCFG_DHCP, 0) == ETH_TAG_DHCP);
    CHECK(eth_netcfg_tag(ETH_NETCFG_DHCP, IP(169, 254, 10, 20)) == ETH_TAG_AUTOIP);
    CHECK(eth_netcfg_tag(ETH_NETCFG_STATIC, IP(192, 168, 1, 9)) == ETH_TAG_STATIC);
    CHECK(strcmp(eth_netcfg_tag_text(ETH_TAG_DHCP), "DHCP") == 0);
    CHECK(strcmp(eth_netcfg_tag_text(ETH_TAG_AUTOIP), "AUTOIP") == 0);
    CHECK(strcmp(eth_netcfg_tag_text(ETH_TAG_STATIC), "STATIC") == 0);
}

int main(void)
{
    test_mask();
    test_validate();
    test_parse_format();
    test_overlap();
    test_defaults();
    test_tag();
    printf("test_eth_netcfg: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed == 0 ? 0 : 1;
}
