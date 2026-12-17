/* Ethernet address configuration: validation, parsing, formatting and defaults.
 *
 * Pure C, no ESP-IDF dependency (host tests in tests/test_eth_netcfg.c). All addresses are
 * host byte order uint32_t (a.b.c.d = a<<24 | b<<16 | c<<8 | d), 0 = unset.
 * ethernet_manager converts to network byte order for NVS and lwIP. */
#ifndef ETH_NETCFG_H
#define ETH_NETCFG_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    ETH_NETCFG_DHCP = 0,
    ETH_NETCFG_STATIC = 1
} eth_netcfg_mode_t;

typedef struct
{
    uint8_t mode; /* eth_netcfg_mode_t */
    uint32_t ip;
    uint32_t mask;
    uint32_t gw;   /* 0 = none */
    uint32_t dns1; /* 0 = none */
    uint32_t dns2; /* 0 = none */
} eth_netcfg_t;

typedef enum {
    ETH_NETCFG_OK = 0,
    ETH_NETCFG_ERR_BAD_MODE,
    ETH_NETCFG_ERR_BAD_IP,
    ETH_NETCFG_ERR_BAD_MASK,
    ETH_NETCFG_ERR_BAD_GW,
    ETH_NETCFG_ERR_BAD_DNS1,
    ETH_NETCFG_ERR_BAD_DNS2
} eth_netcfg_err_t;

typedef enum {
    ETH_TAG_DHCP = 0,
    ETH_TAG_AUTOIP,
    ETH_TAG_STATIC
} eth_netcfg_tag_t;

/* DHCP is always valid and ignores the other fields. */
eth_netcfg_err_t eth_netcfg_validate(const eth_netcfg_t *cfg);

/* At most 16 characters, for the LCD. */
const char *eth_netcfg_err_short(eth_netcfg_err_t err);
/* Sentence for the web JSON. */
const char *eth_netcfg_err_text(eth_netcfg_err_t err);

/* Contiguous mask with prefix 8..30. */
bool eth_netcfg_mask_valid(uint32_t mask);
/* Prefix length of a contiguous mask (0 when the mask is not contiguous). */
int eth_netcfg_prefix(uint32_t mask);
/* Mask for a prefix 0..32 (0 outside that range). */
uint32_t eth_netcfg_mask_from_prefix(int prefix);

/* Strict dotted quad: 4 decimal octets 0-255 (1 to 3 digits, leading zeros read as
 * decimal), no whitespace. Leaves *out untouched on failure. */
bool eth_netcfg_parse(const char *s, uint32_t *out);
/* "a.b.c.d" plus NUL (16 bytes). */
void eth_netcfg_format(uint32_t ip, char out[16]);

/* True when a STATIC config shares address space with the Wi-Fi lease. False for DHCP, when
 * the Wi-Fi IP or mask is 0 and when the Wi-Fi IP is link-local. */
bool eth_netcfg_overlaps(const eth_netcfg_t *eth, uint32_t wifi_ip, uint32_t wifi_mask);

/* Starting values for the STATIC editor. */
void eth_netcfg_defaults_for_static(eth_netcfg_t *cfg, uint32_t cur_ip, uint32_t cur_mask);

/* Label of the active addressing: STATIC when mode is static, AUTOIP when a DHCP-mode
 * interface holds a 169.254/16 address, else DHCP. */
eth_netcfg_tag_t eth_netcfg_tag(uint8_t mode, uint32_t ip);
const char *eth_netcfg_tag_text(eth_netcfg_tag_t tag);

#endif /* ETH_NETCFG_H */
