/* Ethernet address configuration rules. Pure C, see eth_netcfg.h. */
#include "eth_netcfg.h"

#include <stddef.h>

#define FIRST_OCTET(ip) ((ip) >> 24)

static bool is_link_local(uint32_t ip)
{
    return (ip >> 16) == 0xA9FEu;
}

/* Address that can never be a unicast host address, whatever the mask. */
static bool is_unusable_unicast(uint32_t ip)
{
    return ip == 0 || FIRST_OCTET(ip) == 127 || ip >= 0xE0000000u || is_link_local(ip);
}

static bool is_net_or_bcast(uint32_t ip, uint32_t mask)
{
    return (ip & ~mask) == 0 || (ip & ~mask) == ~mask;
}

static bool ip_ok(uint32_t ip, uint32_t mask)
{
    return !is_unusable_unicast(ip) && !is_net_or_bcast(ip, mask);
}

static bool gw_ok(uint32_t gw, uint32_t ip, uint32_t mask)
{
    if (gw == 0)
    {
        return true;
    }
    return gw != ip && (gw & mask) == (ip & mask) && !is_net_or_bcast(gw, mask) && !is_unusable_unicast(gw);
}

static bool dns_ok(uint32_t dns)
{
    return dns == 0 || !is_unusable_unicast(dns);
}

bool eth_netcfg_mask_valid(uint32_t mask)
{
    int p = eth_netcfg_prefix(mask);
    return p >= 8 && p <= 30;
}

int eth_netcfg_prefix(uint32_t mask)
{
    int p = 0;
    while (p < 32 && (mask & (0x80000000u >> p)) != 0)
    {
        p++;
    }
    /* Contiguous when everything after the leading ones is zero. */
    if (p < 32 && (mask << p) != 0)
    {
        return 0;
    }
    return p;
}

uint32_t eth_netcfg_mask_from_prefix(int prefix)
{
    if (prefix < 1 || prefix > 32)
    {
        return 0;
    }
    return 0xFFFFFFFFu << (32 - prefix);
}

eth_netcfg_err_t eth_netcfg_validate(const eth_netcfg_t *cfg)
{
    if (cfg == NULL || (cfg->mode != ETH_NETCFG_DHCP && cfg->mode != ETH_NETCFG_STATIC))
    {
        return ETH_NETCFG_ERR_BAD_MODE;
    }
    if (cfg->mode == ETH_NETCFG_DHCP)
    {
        return ETH_NETCFG_OK;
    }
    if (is_unusable_unicast(cfg->ip))
    {
        return ETH_NETCFG_ERR_BAD_IP;
    }
    if (!eth_netcfg_mask_valid(cfg->mask))
    {
        return ETH_NETCFG_ERR_BAD_MASK;
    }
    if (!ip_ok(cfg->ip, cfg->mask))
    {
        return ETH_NETCFG_ERR_BAD_IP;
    }
    if (!gw_ok(cfg->gw, cfg->ip, cfg->mask))
    {
        return ETH_NETCFG_ERR_BAD_GW;
    }
    if (!dns_ok(cfg->dns1))
    {
        return ETH_NETCFG_ERR_BAD_DNS1;
    }
    if (!dns_ok(cfg->dns2))
    {
        return ETH_NETCFG_ERR_BAD_DNS2;
    }
    return ETH_NETCFG_OK;
}

const char *eth_netcfg_err_short(eth_netcfg_err_t err)
{
    switch (err)
    {
    case ETH_NETCFG_OK:
        return "OK";
    case ETH_NETCFG_ERR_BAD_MODE:
        return "BAD MODE";
    case ETH_NETCFG_ERR_BAD_IP:
        return "BAD IP";
    case ETH_NETCFG_ERR_BAD_MASK:
        return "BAD MASK";
    case ETH_NETCFG_ERR_BAD_GW:
        return "BAD GATEWAY";
    case ETH_NETCFG_ERR_BAD_DNS1:
        return "BAD DNS1";
    case ETH_NETCFG_ERR_BAD_DNS2:
        return "BAD DNS2";
    }
    return "BAD CONFIG";
}

const char *eth_netcfg_err_text(eth_netcfg_err_t err)
{
    switch (err)
    {
    case ETH_NETCFG_OK:
        return "ok";
    case ETH_NETCFG_ERR_BAD_MODE:
        return "Invalid mode (use dhcp or static)";
    case ETH_NETCFG_ERR_BAD_IP:
        return "Invalid ip (must be a usable unicast address, not network, broadcast, loopback, multicast or 169.254.x.x)";
    case ETH_NETCFG_ERR_BAD_MASK:
        return "Invalid mask (must be contiguous, prefix 8 to 30)";
    case ETH_NETCFG_ERR_BAD_GW:
        return "Invalid gw (must be empty or a host address inside the ip subnet, different from ip)";
    case ETH_NETCFG_ERR_BAD_DNS1:
        return "Invalid dns1 (must be empty or a unicast address)";
    case ETH_NETCFG_ERR_BAD_DNS2:
        return "Invalid dns2 (must be empty or a unicast address)";
    }
    return "Invalid network configuration";
}

bool eth_netcfg_parse(const char *s, uint32_t *out)
{
    if (s == NULL || out == NULL)
    {
        return false;
    }
    uint32_t value = 0;
    for (int octet = 0; octet < 4; octet++)
    {
        int digits = 0;
        uint32_t n = 0;
        while (s[0] >= '0' && s[0] <= '9')
        {
            n = n * 10u + (uint32_t)(s[0] - '0');
            digits++;
            s++;
            if (digits > 3)
            {
                return false;
            }
        }
        if (digits == 0 || n > 255u)
        {
            return false;
        }
        value = (value << 8) | n;
        if (octet < 3)
        {
            if (s[0] != '.')
            {
                return false;
            }
            s++;
        }
    }
    if (s[0] != '\0')
    {
        return false;
    }
    *out = value;
    return true;
}

static char *put_octet(char *p, uint32_t v)
{
    if (v >= 100u)
    {
        *p++ = (char)('0' + v / 100u);
    }
    if (v >= 10u)
    {
        *p++ = (char)('0' + (v / 10u) % 10u);
    }
    *p++ = (char)('0' + v % 10u);
    return p;
}

void eth_netcfg_format(uint32_t ip, char out[16])
{
    char *p = out;
    for (int shift = 24; shift >= 0; shift -= 8)
    {
        p = put_octet(p, (ip >> shift) & 0xFFu);
        if (shift > 0)
        {
            *p++ = '.';
        }
    }
    *p = '\0';
}

bool eth_netcfg_overlaps(const eth_netcfg_t *eth, uint32_t wifi_ip, uint32_t wifi_mask)
{
    if (eth == NULL || eth->mode != ETH_NETCFG_STATIC || eth->ip == 0 || wifi_ip == 0 || wifi_mask == 0 ||
        is_link_local(wifi_ip))
    {
        return false;
    }
    /* The shorter prefix is the wider network; two subnets overlap when equal under it. */
    uint32_t m = eth->mask & wifi_mask;
    return (eth->ip & m) == (wifi_ip & m);
}

void eth_netcfg_defaults_for_static(eth_netcfg_t *cfg, uint32_t cur_ip, uint32_t cur_mask)
{
    cfg->mode = ETH_NETCFG_STATIC;
    cfg->mask = eth_netcfg_mask_valid(cur_mask) ? cur_mask : eth_netcfg_mask_from_prefix(24);
    cfg->ip = ip_ok(cur_ip, cfg->mask) ? cur_ip : 0;
    cfg->gw = 0;
    if (cfg->ip != 0)
    {
        uint32_t gw = (cfg->ip & 0xFFFFFF00u) | 1u;
        if (gw != cfg->ip && gw_ok(gw, cfg->ip, cfg->mask))
        {
            cfg->gw = gw;
        }
    }
    cfg->dns1 = cfg->gw;
    cfg->dns2 = 0;
}

eth_netcfg_tag_t eth_netcfg_tag(uint8_t mode, uint32_t ip)
{
    if (mode == ETH_NETCFG_STATIC)
    {
        return ETH_TAG_STATIC;
    }
    return is_link_local(ip) ? ETH_TAG_AUTOIP : ETH_TAG_DHCP;
}

const char *eth_netcfg_tag_text(eth_netcfg_tag_t tag)
{
    switch (tag)
    {
    case ETH_TAG_AUTOIP:
        return "AUTOIP";
    case ETH_TAG_STATIC:
        return "STATIC";
    case ETH_TAG_DHCP:
        break;
    }
    return "DHCP";
}
