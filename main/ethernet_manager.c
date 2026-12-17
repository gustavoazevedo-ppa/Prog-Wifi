#include "ethernet_manager.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_eth.h"
#include "esp_eth_enc28j60.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/def.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "wifi_manager.h"
#include <string.h>


#define ETHERNET_ENABLED \
    1 // 1 = Ethernet on, 0 = Ethernet disabled (driver never started, Wi-Fi only)

#define CONFIG_EXAMPLE_ENC28J60_SPI_HOST 2
#define CONFIG_EXAMPLE_ENC28J60_SCLK_GPIO 18
#define CONFIG_EXAMPLE_ENC28J60_MOSI_GPIO 23
#define CONFIG_EXAMPLE_ENC28J60_MISO_GPIO 19
#define CONFIG_EXAMPLE_ENC28J60_CS_GPIO 5
#define CONFIG_EXAMPLE_ENC28J60_SPI_CLOCK_MHZ 20
#define CONFIG_EXAMPLE_ENC28J60_INT_GPIO 4

bool ethernet_connected = false;
EventGroupHandle_t eth_event_group;
#define ETH_CONNECTED_BIT BIT0

static esp_netif_t *s_eth_netif = NULL;
static esp_eth_handle_t s_eth_handle = NULL;
static esp_eth_mac_t *s_eth_mac = NULL;

#define TAG "ETHMGR"
#define ETH_NVS_NAMESPACE "eth"

static SemaphoreHandle_t s_lock =
    NULL; // serializes ethernet_set_config / apply

// Forward declarations for static helpers
static void ethernet_apply_saved_config(void);

// Modified Ethernet event handler
static void eth_event_handler(void *arg, esp_event_base_t event_base,
                              int32_t event_id, void *event_data)
{
    ESP_LOGI(TAG, "eth_event_handler: event_base=%s, event_id=%ld", event_base,
             event_id);
    if (event_base == ETH_EVENT) {
        switch (event_id) {
        case ETHERNET_EVENT_CONNECTED:
            ESP_LOGI(TAG, "Ethernet Link Up");
            ethernet_connected = true;
            xEventGroupSetBits(eth_event_group, ETH_CONNECTED_BIT);
            break;
        case ETHERNET_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "Ethernet Link Down");
            ethernet_connected = false;
            xEventGroupClearBits(eth_event_group, ETH_CONNECTED_BIT);
            break;
        case ETHERNET_EVENT_START:
            ESP_LOGI(TAG, "Ethernet Started");
            break;
        case ETHERNET_EVENT_STOP:
            ESP_LOGI(TAG, "Ethernet Stopped");
            break;
        default:
            break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_ETH_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
    // AutoIP (169.254.x.x) followed by a DHCP lease is expected, not an error.
        eth_netcfg_t saved;
        ethernet_get_config(&saved);
        eth_netcfg_tag_t tag =
            eth_netcfg_tag(saved.mode, lwip_ntohl(event->ip_info.ip.addr));
        ESP_LOGI(TAG, "Ethernet Got IP: " IPSTR " (%s)", IP2STR(&event->ip_info.ip),
                 eth_netcfg_tag_text(tag));
    }
}

// Ethernet initialization function
bool ethernet_is_enabled(void)
{
    return ETHERNET_ENABLED != 0;
}

void ethernet_get_mac(uint8_t mac[6])
{
  /* ENC28J60 doesn't burn any factory MAC address, we derive one from the
     ESP32's unique eFuse MAC to ensure each device gets a distinct Ethernet
     address. */
    esp_efuse_mac_get_default(mac);
    mac[0] = 0x02; // locally administered, unicast
}

void ethernet_init(void)
{
    if (!ETHERNET_ENABLED) {
        ESP_LOGW(TAG, "Ethernet disabled (ETHERNET_ENABLED=0): driver not started");
        return;
    }

    eth_event_group = xEventGroupCreate();
    s_lock = xSemaphoreCreateMutex();
    configASSERT(s_lock != NULL);

    ESP_ERROR_CHECK(gpio_install_isr_service(0));

    spi_bus_config_t buscfg = {
        .miso_io_num = CONFIG_EXAMPLE_ENC28J60_MISO_GPIO,
        .mosi_io_num = CONFIG_EXAMPLE_ENC28J60_MOSI_GPIO,
        .sclk_io_num = CONFIG_EXAMPLE_ENC28J60_SCLK_GPIO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    ESP_ERROR_CHECK(
        spi_bus_initialize(CONFIG_EXAMPLE_ENC28J60_SPI_HOST, &buscfg, 1));

  /* ENC28J60 ethernet driver is based on spi driver */
    spi_device_interface_config_t devcfg = {
        .command_bits = 3,
        .address_bits = 5,
        .mode = 0,
        .clock_speed_hz = CONFIG_EXAMPLE_ENC28J60_SPI_CLOCK_MHZ * 1000 * 1000,
        .spics_io_num = CONFIG_EXAMPLE_ENC28J60_CS_GPIO,
        .queue_size = 20,
        .cs_ena_posttrans =
            enc28j60_cal_spi_cs_hold_time(CONFIG_EXAMPLE_ENC28J60_SPI_CLOCK_MHZ),
    };

    spi_device_handle_t spi_handle = NULL;
    ESP_ERROR_CHECK(spi_bus_add_device(CONFIG_EXAMPLE_ENC28J60_SPI_HOST, &devcfg,
                                       &spi_handle));

    eth_enc28j60_config_t enc28j60_config =
        ETH_ENC28J60_DEFAULT_CONFIG(CONFIG_EXAMPLE_ENC28J60_SPI_HOST, &devcfg);
    enc28j60_config.int_gpio_num = CONFIG_EXAMPLE_ENC28J60_INT_GPIO;

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    esp_eth_mac_t *mac = esp_eth_mac_new_enc28j60(&enc28j60_config, &mac_config);
    s_eth_mac = mac;

    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.autonego_timeout_ms =
        0; // ENC28J60 doesn't support auto-negotiation
    phy_config.reset_gpio_num =
        -1; // ENC28J60 doesn't have a pin to reset internal PHY
    esp_eth_phy_t *phy = esp_eth_phy_new_enc28j60(&phy_config);

    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);
    eth_config.check_link_period_ms =
        100; /* default is 2000: faster link-up detection at boot */
    esp_eth_handle_t eth_handle = NULL;
    ESP_ERROR_CHECK(esp_eth_driver_install(&eth_config, &eth_handle));
    s_eth_handle = eth_handle;

    uint8_t eth_mac[6];
    ethernet_get_mac(eth_mac);
    mac->set_addr(mac, eth_mac);

  // Create default Ethernet station (eth) network interface
    esp_netif_config_t netif_cfg = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *eth_netif = esp_netif_new(&netif_cfg);
    esp_eth_netif_glue_handle_t eth_netif_glue =
        esp_eth_new_netif_glue(eth_handle);
    ESP_ERROR_CHECK(esp_netif_attach(eth_netif, eth_netif_glue));

  // Register event handlers
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID,
                                               &eth_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP,
                                               &eth_event_handler, NULL));

  // Start Ethernet driver
    ESP_ERROR_CHECK(esp_eth_start(eth_handle));

    s_eth_netif = eth_netif;

  // Restore static IP from NVS if previously configured
    ethernet_apply_saved_config();
}

esp_netif_t *ethernet_get_netif(void)
{
    return s_eth_netif;
}

bool ethernet_get_link(int *speed_mbps, bool *full_duplex)
{
    if (s_eth_handle == NULL || !ethernet_connected) {
        return false;
    }
    eth_speed_t speed = ETH_SPEED_10M;
    eth_duplex_t duplex = ETH_DUPLEX_HALF;
    if (esp_eth_ioctl(s_eth_handle, ETH_CMD_G_SPEED, &speed) != ESP_OK ||
        esp_eth_ioctl(s_eth_handle, ETH_CMD_G_DUPLEX_MODE, &duplex) != ESP_OK) {
        return false;
    }
    if (speed_mbps != NULL) {
        *speed_mbps = (speed == ETH_SPEED_100M) ? 100 : 10;
    }
    if (full_duplex != NULL) {
        *full_duplex = (duplex == ETH_DUPLEX_FULL);
    }
    return true;
}

// --- Addressing configuration ---

static uint32_t to_host(uint32_t net)
{
    return lwip_ntohl(net);
}
static uint32_t to_net(uint32_t host)
{
    return lwip_htonl(host);
}

bool ethernet_get_config(eth_netcfg_t *cfg)
{
    if (cfg == NULL) {
        return false;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->mode = ETH_NETCFG_DHCP;

    nvs_handle_t h;
    if (nvs_open(ETH_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        return true; // no namespace: DHCP
    }
    uint8_t mode = 0;
    nvs_get_u8(h, "mode", &mode);
    if (mode == ETH_NETCFG_STATIC) {
        eth_netcfg_t s = {.mode = ETH_NETCFG_STATIC};
        uint32_t v = 0;
        if (nvs_get_u32(h, "ip", &v) == ESP_OK) {
            s.ip = to_host(v);
        }
        v = 0;
        if (nvs_get_u32(h, "mask", &v) == ESP_OK) {
            s.mask = to_host(v);
        }
        v = 0;
        if (nvs_get_u32(h, "gw", &v) == ESP_OK) {
            s.gw = to_host(v);
        }
        v = 0;
        if (nvs_get_u32(h, "dns1", &v) == ESP_OK) {
            s.dns1 = to_host(v);
        }
        v = 0;
        if (nvs_get_u32(h, "dns2", &v) == ESP_OK) {
            s.dns2 = to_host(v);
        }
        if (eth_netcfg_validate(&s) == ETH_NETCFG_OK) {
            *cfg = s;
        } else {
            ESP_LOGW(TAG, "Stored static config is invalid, using DHCP");
        }
    }
    nvs_close(h);
    return true;
}

static bool ethernet_save_to_nvs(const eth_netcfg_t *cfg)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(ETH_NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return false;
    }

    if (cfg->mode == ETH_NETCFG_STATIC) {
        err = nvs_set_u8(h, "mode", ETH_NETCFG_STATIC);
        if (err == ESP_OK)
            err = nvs_set_u32(h, "ip", to_net(cfg->ip));
        if (err == ESP_OK)
            err = nvs_set_u32(h, "mask", to_net(cfg->mask));
        if (err == ESP_OK)
            err = nvs_set_u32(h, "gw", to_net(cfg->gw));
        if (err == ESP_OK)
            err = nvs_set_u32(h, "dns1", to_net(cfg->dns1));
        if (err == ESP_OK)
            err = nvs_set_u32(h, "dns2", to_net(cfg->dns2));
    } else {
        err = nvs_erase_all(h); // absent keys mean DHCP
    }
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS write failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

// Static: stop the DHCP client (this also stops AutoIP) and set the address.
// With the DHCP client stopped, esp_netif_set_ip_info() clears the stale DNS
// servers itself, so only the wanted ones are set afterwards
// (esp_netif_set_dns_info() rejects 0.0.0.0).
static bool ethernet_apply_static(const eth_netcfg_t *cfg)
{
    esp_err_t err = esp_netif_dhcpc_stop(s_eth_netif);
    if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
        ESP_LOGE(TAG, "Failed to stop DHCP: %s", esp_err_to_name(err));
        return false;
    }

    esp_netif_ip_info_t ip_info = {0};
    ip_info.ip.addr = to_net(cfg->ip);
    ip_info.netmask.addr = to_net(cfg->mask);
    ip_info.gw.addr = to_net(cfg->gw);

    err = esp_netif_set_ip_info(s_eth_netif, &ip_info);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set IP info: %s", esp_err_to_name(err));
        esp_netif_dhcpc_start(s_eth_netif);
        return false;
    }

    ESP_LOGI(TAG, "Static IP applied: " IPSTR " mask " IPSTR " gw " IPSTR,
             IP2STR(&ip_info.ip), IP2STR(&ip_info.netmask), IP2STR(&ip_info.gw));

    const uint32_t dns[2] = {cfg->dns1, cfg->dns2};
    const esp_netif_dns_type_t types[2] = {ESP_NETIF_DNS_MAIN,
                                           ESP_NETIF_DNS_BACKUP};
    for (int i = 0; i < 2; i++) {
        if (dns[i] == 0) {
            continue;
        }
        esp_netif_dns_info_t dns_info = {0};
        dns_info.ip.u_addr.ip4.addr = to_net(dns[i]);
        dns_info.ip.type = ESP_IPADDR_TYPE_V4;
        err = esp_netif_set_dns_info(s_eth_netif, types[i], &dns_info);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Failed to set DNS%d: %s", i + 1, esp_err_to_name(err));
        } else {
            ESP_LOGI(TAG, "DNS%d: " IPSTR, i + 1, IP2STR(&dns_info.ip.u_addr.ip4));
        }
    }
    return true;
}

// DHCP: only act when the client was stopped (static mode). A running client is
// left alone because esp_netif_dhcpc_start() resets the IP info and would drop
// a valid lease. Before the first link-up the client is in INIT state and
// starts by itself.
static bool ethernet_apply_dhcp(void)
{
    esp_netif_dhcp_status_t status = ESP_NETIF_DHCP_INIT;
    esp_netif_dhcpc_get_status(s_eth_netif, &status);
    if (status != ESP_NETIF_DHCP_STOPPED) {
        return true;
    }
  // Clear the static IP so the framework recognizes the DHCP lease as new. This
  // also clears the static DNS servers (client stopped), and so does
  // esp_netif_dhcpc_start().
    esp_netif_ip_info_t clear_info = {0};
    esp_netif_set_ip_info(s_eth_netif, &clear_info);

    esp_err_t err = esp_netif_dhcpc_start(s_eth_netif);
    if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED) {
        ESP_LOGW(TAG, "Failed to restart DHCP: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "DHCP client restarted");
    return true;
}

// Caller holds s_lock.
static bool ethernet_apply(const eth_netcfg_t *cfg)
{
    if (s_eth_netif == NULL) {
        ESP_LOGE(TAG, "Ethernet netif not initialized");
        return false;
    }
    return cfg->mode == ETH_NETCFG_STATIC ? ethernet_apply_static(cfg)
                                          : ethernet_apply_dhcp();
}

static void ethernet_apply_saved_config(void)
{
    eth_netcfg_t cfg;
    ethernet_get_config(&cfg);
    if (cfg.mode != ETH_NETCFG_STATIC) {
        return; // DHCP (with AutoIP) is the default client behavior
    }
    ESP_LOGI(TAG, "Restoring static IP from NVS");
    if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
        ethernet_apply(&cfg);
        xSemaphoreGive(s_lock);
    }
}

// Deferred apply: applies whatever is saved when the delay ends, so two quick
// ethernet_set_config() calls end with the last one.
static void ethernet_deferred_apply_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS((uint32_t)(uintptr_t)arg));
    eth_netcfg_t cfg;
    ethernet_get_config(&cfg);
    if (xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE) {
        if (!ethernet_apply(&cfg)) {
            ESP_LOGE(TAG, "Deferred apply failed");
        }
        xSemaphoreGive(s_lock);
    }
    vTaskDelete(NULL);
}

// --- Public API ---

eth_set_result_t ethernet_set_config(const eth_netcfg_t *cfg, uint32_t defer_ms,
                                     eth_netcfg_err_t *err_out)
{
    eth_netcfg_err_t verr = eth_netcfg_validate(cfg);
    if (err_out != NULL) {
        *err_out = verr;
    }
    if (verr != ETH_NETCFG_OK) {
        return ETH_SET_INVALID;
    }
    if (!ETHERNET_ENABLED || s_eth_netif == NULL || s_lock == NULL) {
        return ETH_SET_DISABLED;
    }

    eth_set_result_t result = ETH_SET_OK;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!ethernet_save_to_nvs(cfg)) {
        result = ETH_SET_NVS_FAIL;
    } else if (defer_ms > 0) {
        if (xTaskCreate(ethernet_deferred_apply_task, "eth_apply", 3072,
                        (void *)(uintptr_t)defer_ms, 5, NULL) != pdPASS) {
            ESP_LOGE(TAG, "Failed to start deferred apply task");
            result = ETH_SET_APPLY_FAIL;
        }
    } else if (!ethernet_apply(cfg)) {
        result = ETH_SET_APPLY_FAIL;
    }
    xSemaphoreGive(s_lock);
    return result;
}

eth_netcfg_tag_t ethernet_get_tag(void)
{
    eth_netcfg_t saved;
    ethernet_get_config(&saved);
    uint32_t ip = 0;
    esp_netif_ip_info_t info;
    if (s_eth_netif != NULL &&
        esp_netif_get_ip_info(s_eth_netif, &info) == ESP_OK) {
        ip = to_host(info.ip.addr);
    }
    return eth_netcfg_tag(saved.mode, ip);
}

bool ethernet_overlaps_wifi(const eth_netcfg_t *cfg)
{
    esp_netif_t *wifi = wifi_get_netif();
    esp_netif_ip_info_t info;
    if (cfg == NULL || wifi == NULL ||
        esp_netif_get_ip_info(wifi, &info) != ESP_OK) {
        return false;
    }
    return eth_netcfg_overlaps(cfg, to_host(info.ip.addr),
                               to_host(info.netmask.addr));
}