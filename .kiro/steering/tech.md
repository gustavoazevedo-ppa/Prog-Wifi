# Tech stack and conventions

## Stack

- **ESP-IDF v5.4.4**, target ESP32, C (no C++). Build rules are in `build.md`; follow them.
- FreeRTOS tasks and timers, `esp_http_server`, `esp_http_client`, `esp_https_ota`, `esp_encrypted_img` (managed component, `^2.7.1`), `esp-tls`/mbedtls, `cJSON` (`json` component), NVS.
- Ethernet: vendored, patched ENC28J60 driver over SPI. See `enc28j60-vendored.md`; never replace it with the managed copy.
- Managed components live in `managed_components/` and are resolved by the IDF Component Manager (`dependencies.lock`). Do not hand-edit them.

## Config files

- `sdkconfig.defaults` (plus per-chip variants) holds intended config. `sdkconfig` is generated; change options through defaults, not by hand.
- `partitions.csv` defines the OTA layout. Changing it affects fielded units, so flag it before editing.
- `main/idf_component.yml` declares managed dependencies only. New `main` sources must be added to `SRCS` in `main/CMakeLists.txt`, and new IDF components to `REQUIRES` / `PRIV_REQUIRES`.

## Ethernet addressing

- Ethernet is DHCP with AutoIP fallback, or a static address chosen by the user (`/admin/network`, selector menu). Wi-Fi is always DHCP and also gets AutoIP.
- lwIP options live in `sdkconfig.defaults`: `CONFIG_LWIP_AUTOIP=y`, `CONFIG_LWIP_AUTOIP_TRIES=5` (DHCP attempts before AutoIP), `CONFIG_LWIP_AUTOIP_MAX_CONFLICTS=9`, `CONFIG_LWIP_AUTOIP_RATE_LIMIT_INTERVAL=20`, `CONFIG_LWIP_DHCP_DOES_ACD_CHECK=y` (replaces `DHCP_DOES_ARP_CHECK`).
- Storage: NVS namespace `eth`, keys `mode` (u8), `ip`, `mask`, `gw`, `dns1`, `dns2` (u32). An absent or invalid namespace means DHCP, so a flash format returns the unit to DHCP. No `NVS_SCHEMA_VERSION` bump (still 1), because nothing existing changed.
- DNS servers are global in lwIP (shared by Wi-Fi and Ethernet). `esp_netif_set_ip_info` / `esp_netif_dhcpc_start` clear them, so DHCP mode needs no explicit reset.
- `/admin/network` raised `max_uri_handlers` of the HTTP server to 20.
- `sdkconfig.defaults` now carries every non-default setting of the shipped build (captured with `idf.py save-defconfig`: 4 MB flash, custom partition table, size optimization, log levels, fallback DNS 8.8.8.8, no EMAC, Wi-Fi IRAM options, HTTP basic auth, MQTT 5, HKDF). Deleting `sdkconfig` and rebuilding regenerates an identical file (checked; only `CONFIG_IDF_INIT_VERSION` differs). After adding a menuconfig-only setting, run `.\scripts\build.ps1 save-defconfig` and merge the new lines into `sdkconfig.defaults`, otherwise a regenerated `sdkconfig` silently loses it.

## Secrets

- `cert/` (AWS certs and keys) and `main/ota_decrypt_priv.pem` are secrets. Do not print, copy or commit their contents. The checked-in `ota_decrypt_priv.pem` is a dev-only key; release swaps in the real one.
- The API key and console credentials are inline constants in the code for now (`preset_server.c`). Do not log them.

## Code conventions

- Each module is a `.c`/`.h` pair in `main/` with a short purpose comment, a `#define TAG` for logging and `ESP_LOGx` for output (no `printf`).
- Include guards in the form `NAME_H`. Public functions are prefixed by module (`wifi_`, `ethernet_`, `nvs_`, `ota_`, `preset_server_`, `log_server_`, `admin_api_`, `http_log_`, `selector_`).
- Brace style: K&R, Linux variant as in ESP-IDF (function opening brace on its own line, all other braces attached: `if (x) {`, `} else {`), 4-space indent. `.clang-format` at the root encodes it (no line wrap, no include sorting, trailing comments left as written); `main/` and `tests/` are formatted with it (esp-clang 18 `clang-format`), the vendored `components/enc28j60/` is not. Run `.\scripts\format.ps1` after editing C files (`-Check` only reports); the pre-commit hook in `.githooks/` refuses unformatted staged files, and `.vscode/settings.json` points clangd (format-on-save) at the same esp-clang 18. Hand-aligned tables sit between `// clang-format off` / `// clang-format on`.
- HTTP handlers register through `http_log_register()` and use `http_log_set_status()` / `http_log_send_err()` instead of the raw `httpd_*` equivalents, so requests are logged.
- Keep handler stacks small: long work goes to a separate task using the `http_log_async_*` helpers.
- JSON responses: `Content-Type: application/json`, `Content-Length` set (no chunked), ASCII only, stable shape and types. Be lenient on input, strict on output.
- Both Wi-Fi and Ethernet must work for every network feature; do not assume one interface.
- Admin actions are refused while a test run is active (`preset_server_run_active()`, `admin_api_blocks_runs()`).
- NVS layout is versioned (`NVS_SCHEMA_VERSION` in `nvs_schema.h`). Changing stored keys or layout needs a version bump, which erases NVS on upgrade. Flag that to the user.

## Boot sequence (main.c)

Log hook, NVS init, schema check, boot-loop check, boot counters, netif and event loop, Ethernet (no-op when `ETHERNET_ENABLED` is 0), LEDs, Wi-Fi, OTA button, encoder input, preset server, log server, selector bridge, then mark the app valid only if the HTTP server is running. A 30 s timer marks the boot healthy. Keep this order unless there is a reason to change it.

## Hardware notes

- Status LEDs are active-low: `WIFI_LED_PIN` GPIO33, `ETH_LED_PIN` GPIO32.
- The OTA process owns the ETH LED while it runs (`ota_button_leds_busy()`).
- External encoder input (CN9, `encoder_input`): ENCA GPIO36 (module pin 4), ENCB GPIO39 (module pin 5), input-only, external 2K2 pull-ups and a 1K + 100 nF filter (corner about 700 Hz, limits the max pulse rate). One PCNT unit decodes X4. CN9 pin 1 is 15 V, so the encoder must have open-collector outputs.
- Reserved, not implemented: GPIO27 and GPIO14 go to an external generic IO module (operator button input, optional light output), each with a 100k external pull-up and a 1k series resistor. GPIO21 is wired to the ENC28J60 RST line and is not driven by the firmware. Details in `docs/selector-protocol.md`.
- Selector bridge UARTs, 9600 8N1, 3.3 V (see `docs/selector-protocol.md` and `docs/selector-bridge-design.md`): UART1 faces the real selector (TX GPIO25, RX GPIO26), UART2 faces the central / DUT (TX GPIO17, RX GPIO16). UART2 is also the link for the jig and connect protocols (one dialect at a time), so a jig test and the bridge never drive it together. The module is an ESP32-WROOM-32D (no PSRAM, GPIO16/17 free).
