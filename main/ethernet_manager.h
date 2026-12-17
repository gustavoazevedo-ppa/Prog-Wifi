#pragma once
#include "esp_netif.h"
#include "eth_netcfg.h"
#include <stdint.h>
#include <stdbool.h>

void ethernet_init(void); // no-op when ETHERNET_ENABLED is 0 in ethernet_manager.c
bool ethernet_is_enabled(void);
esp_netif_t *ethernet_get_netif(void);

// The MAC address used by the ENC28J60, derived from the eFuse MAC. Available even when
// Ethernet is disabled or the link is down.
void ethernet_get_mac(uint8_t mac[6]);

// Physical link state. Returns true when the link is up; then *speed_mbps (10 or 100)
// and *full_duplex are filled in (either pointer may be NULL). When the link is down
// (or the driver is not installed) returns false and leaves the outputs untouched.
bool ethernet_get_link(int *speed_mbps, bool *full_duplex);

// Addressing configuration (all addresses in eth_netcfg_t are HOST byte order).
// Saved in NVS namespace "eth": keys mode (u8, 1 = static), ip, mask, gw, dns1, dns2
// (u32, network byte order). An empty namespace means DHCP (the default, also after an
// NVS format). DHCP mode runs the lwIP DHCP client with AutoIP as the fallback.
typedef enum {
    ETH_SET_OK = 0,
    ETH_SET_INVALID,   // *err_out says which field
    ETH_SET_DISABLED,  // ETHERNET_ENABLED is 0 or the driver is not up
    ETH_SET_NVS_FAIL,
    ETH_SET_APPLY_FAIL // saved, but applying to the interface failed
} eth_set_result_t;

// The saved configuration. DHCP when NVS is empty, unreadable or holds an invalid static
// config. Returns false only when cfg is NULL. Works while Ethernet is disabled.
bool ethernet_get_config(eth_netcfg_t *cfg);

// Validate, save to NVS, then apply. defer_ms > 0 applies from a short-lived task after
// that delay (so an HTTP reply can leave first); 0 applies inline. Calls are serialized
// by a mutex. err_out may be NULL.
eth_set_result_t ethernet_set_config(const eth_netcfg_t *cfg, uint32_t defer_ms,
                                     eth_netcfg_err_t *err_out);

// Saved mode combined with the current IP: DHCP, AUTOIP (169.254/16 while in DHCP mode)
// or STATIC.
eth_netcfg_tag_t ethernet_get_tag(void);

// True when a static cfg shares address space with the current Wi-Fi lease.
bool ethernet_overlaps_wifi(const eth_netcfg_t *cfg);