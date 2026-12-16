# Preset / Test Start API Spec

Source: message from the Stinger side (originally in Portuguese), summarizing what was agreed earlier, plus decisions made afterwards.

## Context and scope

The Prog is a device that receives commands over HTTP on the local network and performs tests and diagnostics through a proprietary UART protocol.

- The UART protocol is not implemented yet. It will come later.
- For now, the "actions" (start tests, apply the preset, etc.) are only logged to the console, using a static constant defined inline in the code.
- The goal of this phase is to validate the HTTP integration with the Stinger: endpoints, payloads, preset lookup and status polling.

## Overview

The Stinger (client) tells the Prog to start a test run for a product. It sends a `POST` with the product info and a base path where preset files live. The Prog fetches a fixed-name config file from that location, using a fallback order, and starts the tests. The Stinger then polls a status endpoint every X seconds until the run finishes.

```
Stinger                                   Prog
   |  POST /iniciar {id, produto, ...}      |
   |--------------------------------------->|  resolve + download preset.conf
   |                                        |  preset now in memory
   |  200 OK (status object, status 1)      |
   |<---------------------------------------|
   |                                        |  uart_task (separate): send to DUT
   |                                        |  via UART, then run the tests
   |                                        |
   |  GET /status   (every X seconds)       |
   |--------------------------------------->|
   |  200 {id, status, message[]}           |
   |<---------------------------------------|
   |  ... until status = 2 or 3             |
```

Base URL: `http://{IP_DO_PROG}`

## General rules

| Topic          | Decision                                                                                                   |
|----------------|------------------------------------------------------------------------------------------------------------|
| Network        | Endpoints must work on both Wi-Fi and Ethernet (ENC28J60).                                                 |
| Authentication | Header `X-API-Key` with a fixed key defined inline as a constant in the code. Requests without a valid key are rejected. |
| Busy           | If a `POST /iniciar` arrives while a run is in progress, reject it and log the event.                       |
| `message`      | Always an array of strings. A single error is a one-item array. Empty array when there is no error.         |
| Leniency       | Be as forgiving as possible on input (see "Forgiving input rules"). Strict on output: stable shape and types. |
| Response format| `Content-Type: application/json`, `Content-Length` set, no chunked encoding, ASCII-only strings, no BOM.    |
| Client         | The Stinger is a custom ERP on TOTVS Protheus (ADVPL). Details of its HTTP client are unknown and will be refined later. |

## Forgiving input rules

- Header names are case-insensitive. `X-API-Key` value is compared exactly.
- `id` accepted as number or numeric string. It is echoed back as received type if possible, otherwise as a number.
- Unknown JSON fields are ignored.
- `Content-Type` is not required to be exactly `application/json`. Parse the body as JSON regardless.
- `produto` is informational only, so it is optional.
- `cliente` and `estado` are optional. A missing or empty one skips that lookup step.
- `caminho` is normalized: a trailing `/` is added if missing. It is optional: when missing or blank, no preset or macro is fetched, the scratchpad is cleared and the test runs without one.
- Surrounding whitespace in string fields is trimmed.
- Hex content: whitespace, line breaks and `*` characters are stripped, upper and lower case both accepted. A `0x` prefix is not expected.
- Inline comments (preset and macro files): `//` and everything after it up to the end of the line is ignored, anywhere in the file, including a comment line before the macro `#` header. Comments are removed right after the download, so they count toward the download limit (`PRESET_MAX_HEX_CHARS`, 6144 bytes) but not toward the 2048-byte macro limit, and the stored text and its CRC do not include them. A single `/` is not a comment and is rejected as an invalid character.
- Only an HTTP 404 on a preset URL moves on to the next location. Any other failure (timeout, 5xx, TLS) is also tried on the next location, and the last error is reported if all fail.

## Endpoint 1: `POST /iniciar`

Sets the preset and starts the tests.

### Request body (JSON)

```json
{
  "id": 1234,
  "produto": "F02303100",
  "cliente": "008249",
  "estado": "SP",
  "caminho": "https://preset.ppa.com.br/agility123/"
}
```

| Field     | Type   | Description                                                                 |
|-----------|--------|-----------------------------------------------------------------------------|
| `id`      | number | Run identifier chosen by the Stinger. Echoed back in `/status`.             |
| `produto` | string | Product code.                                                               |
| `cliente` | string | Customer code. Used for the first (most specific) preset lookup.            |
| `estado`  | string | State (UF). Used for the second lookup.                                     |
| `caminho` | string | Base path of the preset repository. HTTPS, and HTTP in some cases. SMB/FTP are out of scope for now. |

Note: the original example is not valid JSON (missing comma after `id`, and a `//` comment). The real payload must be valid JSON.

### Preset file resolution

The config file always has a fixed name: `preset.conf`. The Prog tries these locations in order and uses the first one that exists:

| Order | URL                                  | Scope    |
|-------|--------------------------------------|----------|
| 1     | `{caminho}/{cliente}/preset.conf`   | Customer |
| 2     | `{caminho}/{estado}/preset.conf`    | State    |
| 3     | `{caminho}/preset.conf`             | Default  |

Example with the values above:

1. `https://preset.ppa.com.br/agility123/008249/preset.conf`
2. `https://preset.ppa.com.br/agility123/SP/preset.conf`
3. `https://preset.ppa.com.br/agility123/preset.conf`

If none exist, the start fails (see error handling, still to be defined).

### Preset file format

- `preset.conf` is a hex-encoded text representation of a binary file.
- The binary holds preset and calibration data for the equipment under test (DUT).
- Size: a few dozen bytes up to 2 KB (binary) in the worst case. That is up to about 4 KB of hex text.
- Current phase: the Prog downloads the file and logs its content to the console.

### Macro file (see `docs/selector-bridge-design.md` section 7c)

- The same hook and the same `preset.conf` name and location order are used. The content is what differs: a macro is **raw text** that starts with `#`, not hex. A preset is hex digits only, so the first non-blank character (after an optional BOM) tells them apart.
- Format: a header line (`#` plus the central's start screen, for example `#MODEL X/V1.2`), then tokens (blanks, tabs and line breaks between tokens are optional, so `3C2c` reads like `3 C 2 c`; two numbers split by a blank add up). A number means "this many central polls with the current keys". A letter is a key event: `B` (minus, Baixo), `C` (plus, Cima), `E` (LEFT, Esquerda), `D` (RIGHT, Direita), uppercase for press and lowercase for release. Example: `3 C 2 c 4 D 1 d 10 E 2 e 30`.
- Limits: 2048 bytes in total. The whole file is validated on download. An invalid macro returns `500`, `status: 3`, `message: ["preset file is not a valid macro"]`, and the previous scratchpad content is kept. A macro over 2048 bytes gets the same `500` with `{url}: preset file is not a valid macro (too large, max 2048 bytes)` and ends the location search (lower-priority locations are not tried). A valid macro is stored from the `#` on (a BOM and blanks before it are dropped).
- The Prog replays the macro as soon as it is downloaded, ignoring the keys of the real selector, and shows the central's screens. `GET /status` reports `status: 1` while it replays, then `2` when the whole script was sent without protocol errors or unexpected central silence, or `3` with the cause in `message` (`macro: central not ready`, `macro: central went silent`, `macro: protocol error` or `macro: selector unavailable`). If the central has not shown its start screen yet, the Prog waits for it for up to 5 s after its last arrival in the menu before failing with `macro: central not ready`. The Prog does not compare the macro with the central model.
- The web page keeps showing the scratchpad as a hex dump. The **Download .conf** button saves a macro as raw text, ready to be uploaded to the preset server.

### TLS

- HTTPS is enough. HTTP may be used in some cases.
- Certificate validation is ignored for now (first phase uses a self-signed CA). This must be revisited before production.

### Timing

- The `POST` replies as soon as the preset has been downloaded, validated and is in memory. It does **not** wait for the UART transfer or for the end of the test.
- The transfer of the binary to the DUT over a 9600 bps UART (about 2.1 s for 2 KB: 10 bits per byte) and the test run happen in a separate task (`uart_task`). They never delay the `POST` reply.
- Feedback is given only by `GET /status`: `status: 1` while the UART transfer and the test run, then `2` or `3`.
- The Stinger HTTP client timeout only has to cover the preset download (worst case 3 URLs x 5 s).

### Response

- `200 OK`: the preset was found and the tests started. The Stinger relies on this code to know the start succeeded.
- Body: may be the same object returned by `GET /status`.
- Failure responses (kept to few, distinct codes; the reason always goes in `message`):

| Case | HTTP code | Body |
|---|---|---|
| Missing or wrong `X-API-Key` | 401 | Empty |
| Invalid JSON or missing `id` | 400 | Status object, `status: 3` |
| Run already in progress | 409 | Status object of the current run (state untouched) |
| Firmware update download, NVS format or reboot in progress (see "Admin endpoints") | 409 | Status object with the request `id`, `status: 3` and `message: ["firmware update in progress, try again later"]` (stored state untouched) |
| Selector in use (the Prog menu is in transparent mode or replaying a macro from the menu, see "Macro file") | 409 | Status object with the request `id`, `status: 3` and `message: ["selector in use, try again later"]` (stored state untouched). Applies to every run, not only macros |
| No `preset.conf` found in any location | 404 | Status object, `status: 3` |
| Invalid hex content, or any other failure | 500 | Status object, `status: 3` |

- The error body is the same object as `GET /status`, so the Stinger can reuse one parser.
- A failed start leaves `/status` reporting `status: 3` with the same `id` and message.
- A rejected request (401, 409) does not change the current run's state. Every rejection is logged.

## Endpoint 2: `GET /status`

Returns the state of the current run. Polled by the Stinger every X seconds. Requires the `X-API-Key` header.

### Response body (JSON)

```json
{
  "id": 1234,
  "status": 1,
  "message": []
}
```

| Field     | Type     | Description                                                          |
|-----------|----------|----------------------------------------------------------------------|
| `id`      | number   | The `id` sent in the `POST /iniciar`.                                |
| `status`  | number   | `1` = Running, `2` = Finished OK, `3` = Finished with ERROR.         |
| `message` | string[] | Error descriptions. Always an array, empty when there is no error.   |

### Status values

| Value | Meaning             | Polling                      |
|-------|---------------------|------------------------------|
| 1     | Running             | Keep polling                 |
| 2     | Finished OK         | Stop polling                 |
| 3     | Finished with ERROR | Stop polling, read `message` |

## Typical flow

1. Stinger sends `POST /iniciar` with the run info and `X-API-Key`.
2. Prog resolves and downloads `preset.conf`, keeps it in memory and replies `200` right away. A separate task then sends it over UART (emulated for now) and runs the tests.
3. Stinger polls `GET /status` every X seconds.
4. When `status` is `2` or `3`, the Stinger stops polling.

## Assumed defaults (to revisit)

Details are still missing and the spec will be updated as the project goes. Until then, these defaults apply:

1. **Simulated run:** after a successful `POST`, the run reports `status: 1` for a few seconds (constant defined inline), then `status: 2`.
2. **Test action:** the future UART action is a log line built from an inline static constant.
3. **UART delay:** emulate the transmission time (about `bytes * 10 / 9600` s) inside `uart_task`, before the simulated run starts. It does not delay the `POST` reply. The `status` stays `1` during this time.
4. **`GET /status` with no run yet (or after reboot):** `200` with `{"id": 0, "status": 0, "message": []}` (idle). Value `0` is an addition to the agreed 1/2/3 and must be confirmed with the Stinger side.
5. **Final status retention:** kept until the next `POST /iniciar` is accepted or the device reboots.
6. **Path safety:** `cliente` and `estado` are rejected (400) if they contain `/`, `\` or `..`.
7. **Fallthrough rule:** see "Forgiving input rules".

## Still unknown (Stinger side)

- Which HTTP call the Stinger uses (`FWRest`, `HttpPost`, ...) and whether it sends `Content-Type: application/json`.
- Whether it can read the body of non-200 responses.
- Polling interval (X seconds) and request timeout. The timeout must exceed the preset download time (the UART transfer is not part of the `POST`).
- Whether `id` is always a number or sometimes a padded string.
- `preset.conf` exact format details and CA used by `preset.ppa.com.br`.

## Implementation notes (firmware)

Code: `main/preset_server.c` / `preset_server.h`, started from `app_main()`.

- Listens on port 80 on all interfaces (Wi-Fi and Ethernet).
- Inline constants at the top of `preset_server.c`: `PRESET_API_KEY` (currently `abcdef12345XYZ`, change it), `PRESET_SIM_RUN_MS` (simulated run, 5000 ms), `PRESET_SIM_ACTION_TEXT`, `PRESET_FETCH_TIMEOUT_MS` (5000 ms per preset URL), `PRESET_MAX_HEX_CHARS`.
- A `400` reply does not change the stored run state (the start was never attempted). `404` and `500` after the request was accepted do set `status: 3`.
- `POST /iniciar` is validated and accepted in the HTTP task, then handed to a worker task (`preset_worker`) using the async handler API of `esp_http_server`. The worker downloads and decodes the preset, then notifies a third task (`uart_task`, `preset_uart`) and sends the reply. `uart_task` does the (emulated) UART transfer and then the (simulated) test run, so neither delays the reply. The HTTP task stays free, so `GET /status` answers right away (status 1 while the preset is downloaded, transferred and tested) and a second `POST` gets `409` immediately until the run ends. Replace the body of `uart_task` when the real UART protocol exists.
- The busy check and the acceptance are one atomic step, so two simultaneous `POST`s cannot both start a run.
- Worst case `POST` time: 3 preset URLs x 5 s timeout (the UART transfer is not included). The client timeout should be above 15 s, 30 s is a safe value.
- Outbound HTTPS to the preset server does not verify the certificate (`CONFIG_ESP_TLS_INSECURE` + `CONFIG_ESP_TLS_SKIP_SERVER_CERT_VERIFY` in `sdkconfig.defaults`). The OTA code still verifies with the certificate bundle. Revisit before production.
- `GET /` and `GET /index.html` serve a **static** HTML page (`main/index.html`, embedded in flash with `EMBED_TXTFILES`, served by `serve_asset()` in `preset_server.c`). Its inline JavaScript fetches `GET /info` and fills the table once on load (reload the page to refresh; there is no auto refresh). Neither route is authenticated (the network is controlled and exclusive). To move the page to SPIFFS/LittleFS later, only the `serve_asset()` callers change.
- `GET /info` returns the device information as JSON, unauthenticated. Fields: `project`, `version`, `build`, `idf`, `hw_version`, `partition`, `wifi` (`enabled`, and when enabled `iface` {`mac`,`ip`}, `ssid`, `rssi`), `ethernet` ({`mac`,`ip`,`link_up`,`speed_mbps`,`duplex`} or null; `speed_mbps` is 10 or 100 and `duplex` is `"half"` or `"full"`, both null while the link is down), `uptime_s`, `partition_usage` (`total_kb`, `used_kb`, `percent`), `heap` (`free`, `min_free`, and for the DMA-capable heap `dma_free`, `dma_min_free` = lowest ever, `dma_largest` = largest free block), `reset_reason`, `boot_count` (every boot, persistent), `panic_count` (cumulative boots after a panic or watchdog reset, persistent), `ota_state` (state of the running image: `new`, `pending_verify`, `valid`, `invalid`, `aborted`, `undefined`; null when no OTA state is recorded, e.g. after flashing over serial), `test_run` (`status`, `status_text`, `id`). Missing values are `null`. Keep the keys in sync with `main/index.html`.
- Remote log console (`log_server.c`): raw TCP on port 2323, one client, read-only except for the two tap keys below. The port is **closed by default** (nothing for a network scanner to see). To use it:
  1. Call `GET` or `POST http://{IP}/console` with HTTP basic auth (`CONSOLE_AUTH_USER` / `CONSOLE_AUTH_PASS` constants in `preset_server.c`, defaults `admin` / `change-me-console`). The `X-API-Key` is not used here. In Postman: Authorization tab, type Basic Auth. A browser also works (it prompts for the credentials).
  2. The port opens for 30 s (`LOG_SERVER_WINDOW_S`) waiting for a connection. Calling `/console` again while waiting restarts the 30 s window.
  3. Connect with `nc {IP} 2323` or `telnet {IP} 2323`. As soon as a client connects the port is closed again, so a second client cannot connect.
  4. When the client disconnects, the session ends and the port stays closed. Call `/console` again to reopen.
  - Replies: `200` opened (or window restarted), `401` bad or missing credentials (with `WWW-Authenticate`), `409` a client is currently connected.
  - Keys typed in the console: `t` turns the selector frame tap on or off (the tap is always switched off when the client disconnects), `r` turns the skipping of repeated tap frames on or off (default: skipped). The console confirms each key with a line such as `[frame tap ON]`. Any other input is ignored.
  - On connect it sends the most recent lines (4 KB ring buffer) and then streams new ones. Lines longer than 319 characters are truncated, and a "bytes dropped" marker appears if the client falls behind. Logs also still go to the UART.
  - The basic auth credentials travel in clear text over HTTP and there is no attempt limit, which is acceptable only on the controlled network.
- Console log lines are prefixed with `PRESET`.
- Request log (`main/http_log.c`): every HTTP request writes one line with tag `HTTP`: client IP, method, URI (with query, never headers or bodies), the status sent and the time spent, e.g. `192.168.1.20 GET /status -> 200 (3 ms, stack_free_min=5200)`. `stack_free_min` is the lowest free stack, in bytes, the HTTP server task (8192 bytes) has ever had; below 1024 the line is marked `LOW` and logged as a warning. Status 400 and above is also logged as a warning. It covers unknown paths and wrong methods too (`404`, `405`). `POST /iniciar` is logged when the worker sends the reply, so its time includes the preset download but not the UART transfer or the test. Lines go to the UART and to the remote log console. To silence them: `esp_log_level_set("HTTP", ESP_LOG_WARN)`. New handlers must be registered with `http_log_register()` (not `httpd_register_uri_handler()`) and set non-200 statuses with `http_log_set_status()` / `http_log_send_err()`, otherwise they are logged as `200`.

## Admin endpoints (field maintenance)

Code: `main/admin_api.c` / `admin_api.h`, registered by `preset_server_start()` on the same HTTP server (port 80, Wi-Fi and Ethernet). The update logic is in `main/ota_button.c` (shared with the 10 s button flow). The web page (`GET /`) has a button for each action.

**Authentication:** HTTP basic auth with the same credentials as `/console` (`CONSOLE_AUTH_USER` / `CONSOLE_AUTH_PASS`). The `X-API-Key` is not used. Credentials travel in clear text, acceptable only on the controlled network.

**Extra header on every `POST`:** `X-Admin: 1` (any value). Browsers cache basic credentials, and a custom header cannot be added by a cross-site request without a CORS preflight, which the device never answers. Without it the reply is `403`. In Postman add it as a header.

| Endpoint | What it does |
|---|---|
| `GET /admin/status` | State of the current or last operation (JSON, see below) |
| `POST /admin/update/check` | Download the manifest and compare versions. Nothing is installed. `?channel=beta` uses the beta manifest |
| `POST /admin/update/apply` | Check, then download, decrypt and write the new image. Does **not** reboot: the image runs after the next reboot. `?channel=beta` as above |
| `POST /admin/format?confirm=yes` | Erase the NVS partition (saved settings, e.g. static IP), then reboot. Without `confirm=yes` the reply is `400`. After this a static IP is gone and the device returns on DHCP |
| `POST /admin/reboot` | Reboot |
| `GET /admin/history` | The last 20 `POST /iniciar` requests since boot, newest first, including rejected ones (JSON, see below) |
| `GET /admin/preset` | The last preset that was downloaded and decoded successfully: metadata plus the hex (JSON). `?format=text` returns only the hex string |
| `POST /admin/preset` | Upload a preset (hex) or macro file as the request body (up to 6144 bytes, `//` comments allowed). Same detection and validation as a file fetched by `POST /iniciar`; stored in the scratchpad with source `upload` (RAM only, lost on reboot) and not replayed. Needs `X-Admin`. Replies: `200` with `{"ok":true,"message":"Stored N bytes (macro)","type":"macro","bytes":N,"crc32":"..."}`, `400` (empty, invalid hex or invalid macro, previous content kept), `409` (test run active, or selector in use), `413` (over 6144 bytes) |
| `GET /admin/network` | Ethernet addressing: current and saved configuration (JSON, see below) |
| `POST /admin/network` | Set Ethernet to DHCP (with AutoIP fallback) or to a static address. Needs `X-Admin`. See below |
| `POST /console` | Open the log console port (unchanged, see above). Does not need `X-Admin` |

**Replies to the `POST`s** are JSON: `{"ok":true|false,"message":"..."}`.

| Code | Meaning |
|---|---|
| 202 | `check` or `apply` started. Poll `GET /admin/status` |
| 200 | `format` or `reboot` accepted. The action happens about 0.8 s later, after the reply is sent |
| 400 | `format` without `?confirm=yes` |
| 401 | Missing or wrong basic auth (with `WWW-Authenticate`) |
| 403 | Missing `X-Admin` header |
| 409 | A test run is in progress, or another admin operation is running |
| 500 | Not enough memory to start the operation |

**`GET /admin/status`** example:

```json
{"op":"idle","progress":0,"running":"1.0.0","remote":"1.0.1","update_available":true,
 "staged":false,"staged_version":"","test_running":false,
 "last":{"op":"check","ok":true,"message":"Update available: 1.0.1"}}
```

| Field | Description |
|---|---|
| `op` | `idle`, `checking`, `updating`, `formatting` or `rebooting` |
| `progress` | 0 to 100 while `op` is `updating` |
| `running` | Version of the running firmware |
| `remote` | Version seen in the last manifest (empty if none yet) |
| `update_available` | The last check found a newer version |
| `staged` / `staged_version` | A new image is already written and runs after a reboot |
| `test_running` | A test run (`/iniciar`) is in progress |
| `last` | Outcome of the last finished operation: `op` (`check`, `update`, `format`), `ok`, `message` |

**`GET /admin/history`** (both history and preset are RAM only: empty after a reboot or a format)

The history records the **request and the download**: what was asked, which preset location matched, the size and CRC, and the HTTP reply that was sent. It is meant to debug request and download problems. It does not follow the run after the reply, so a macro run that fails during the replay still shows `ok` (200) here. Macro and UART protocol level problems are debugged on the log console (port 2323), and the result of the latest run is in `GET /status`.

```json
{"now_s":8077,"entries":[
 {"seq":8,"uptime_s":8441,"id":"1235","product":"F02305200","cliente":"000417","estado":"MG",
  "result":"error","code":404,"level":"none","bytes":null,"crc32":null,"duration_ms":12400},
 {"seq":7,"uptime_s":7978,"id":"1234","product":"F02303100","cliente":"008249","estado":"SP",
  "result":"ok","code":200,"level":"customer","bytes":312,"crc32":"A1B2C3D4","duration_ms":3100}]}
```

| Field | Description |
|---|---|
| `now_s` | Device uptime in seconds when the reply was built (the device has no real clock) |
| `seq` | 1, 2, 3 ... since boot, one per request, also rejected ones |
| `uptime_s` | Uptime when the request arrived |
| `id`, `product`, `cliente`, `estado` | As received (ASCII only, truncated to 23 / 23 / 15 / 7 characters). `null` when missing or not parsed yet (e.g. a `401`) |
| `result` | `running`, `ok` (200), `error` (accepted but failed: 404 or 500) or `rejected` (never started: 400, 401, 409) |
| `code` | HTTP status sent, `null` while running |
| `level` | Which lookup matched: `customer`, `state`, `default`, or `none` (every location returned 404). `null` if not applicable |
| `bytes`, `crc32` | Size and CRC-32 (standard, as zlib / Python `binascii.crc32`, 8 hex digits) of the decoded preset. `null` if none |
| `duration_ms` | Time until the reply was decided, `null` while running |

**`GET /admin/preset`**

```json
{"available":true,"now_s":8077,"seq":7,"id":"1234",
 "source":"https://preset.ppa.com.br/agility123/008249/preset.conf","level":"customer",
 "bytes":312,"crc32":"A1B2C3D4","loaded_s":7978,"hex":"00112233AABB..."}
```

- `hex` is continuous uppercase hex, the same form as `preset.conf`, so it can be diffed against the server file.
- Before the first successful download since boot: `{"available":false,"now_s":N}` (with `?format=text`: `404`).
- A run whose hex fails to decode does **not** replace the stored preset: it keeps the last valid one. The `seq` field tells which run loaded it, so a newer failed request can be told apart from the content shown.
- The **Upload .conf** button of the web page (next to Reload viewer, so it works before any preset exists) sends a file to `POST /admin/preset` and reload the viewer.
- The web page shows history and preset as two independent sections, each with its own refresh button. A history row whose CRC equals the viewer's gets an "in viewer" tag. Neither is loaded automatically, so opening the page does not trigger the password prompt.

**`GET /admin/network`** (Ethernet addressing only; Wi-Fi always uses DHCP, with AutoIP as its fallback)
```json
{"mode":"dhcp","ip":"169.254.12.34","mask":"255.255.0.0","gw":null,"dns1":null,"dns2":null,
 "tag":"AUTOIP","saved":{"mode":"dhcp","ip":null,"mask":null,"gw":null,"dns1":null,"dns2":null},
 "link":true,"enabled":true}
```
- `mode`, `ip`, `mask`, `gw`, `dns1`, `dns2`: what the interface uses now (`null` when 0). `tag` is `DHCP`, `AUTOIP` or `STATIC`. `saved` is the stored configuration (NVS namespace `eth`; nothing stored means DHCP).
- With `mode` `dhcp` the unit asks the DHCP server up to 3 times; if nobody answers it takes a 169.254.x.y address (AutoIP, with conflict detection). A later DHCP lease replaces it.

**`POST /admin/network`** (needs `X-Admin`; JSON body up to 512 bytes)
```json
{"mode":"static","ip":"192.168.0.50","mask":"255.255.255.0","gw":"192.168.0.1","dns1":"8.8.8.8","dns2":""}
```
```json
{"mode":"dhcp"}
```
- `mode`: `static` or `dhcp`. For `static`, `ip` and `mask` are required; `gw`, `dns1`, `dns2` are optional. `mask` accepts dotted (`255.255.255.0`), `24`, `/24`. A `dhcp` request ignores the other fields.
- Reply `200`: `{"ok":true,...}`. The address changes about 800 ms after the reply, so the answer still reaches the client on the old address. If the new address is in the same subnet as the Wi-Fi interface the reply carries a `warning` field (the unit still applies it).
- Errors: `400` (invalid field; the message names it, for example `Invalid mask ...`), `401` (no credentials), `403` (no `X-Admin`), `409` (test run in progress or another admin operation running), `413` (body over 512 bytes), `503` (Ethernet disabled in the firmware), `500` (NVS write or apply failure).
- The DNS servers are global: the ESP-IDF resolver is shared by both interfaces, so a static Ethernet DNS also affects Wi-Fi lookups.
- The web page (`GET /`) has an "Ethernet network" section with a Reload button (loaded on demand, not on page open) and the same fields.

**Rules between tests and maintenance**

- `check`, `apply`, `format` and `reboot` are refused (`409`) while a test run is in progress.
- `POST /iniciar` is refused (`409`, see the error table) while an update **download** (`apply`), a `format` or a `reboot` is in progress. A plain `check` does not block runs.
- The two checks are made so that a test run and an update can never start at the same time.

**Implementation notes**

- `check` and `apply` run in a temporary task (10 KB stack, TLS) and the HTTP task stays free.
- Updates need access to `download.citrox.com.br` (manifest and image, HTTPS) from the field network, including DNS.
- Only one admin operation runs at a time.
- Rollback: the new firmware is marked valid only after the HTTP server has started (`main.c`), not right after boot. If a new image crashes earlier, or the server fails to start, the bootloader goes back to the previous image on the next reset. It is not tied to getting an IP, so a unit booted without a cable keeps a good update.
- Not tested on hardware at the time of writing: the OTA download over Ethernet, and the rollback path with a deliberately bad image.

## Testing with Postman

Replace `{IP}` with the Prog IP (Wi-Fi or Ethernet). Add the header `X-API-Key: abcdef12345XYZ` to every request (or set it as a collection-level header).

### 1. Start a run

- Method: `POST`
- URL: `http://{IP}/iniciar`
- Headers: `X-API-Key`, `Content-Type: application/json`
- Body (raw, JSON):

```json
{
  "id": 1234,
  "produto": "F02303100",
  "cliente": "008249",
  "estado": "SP",
  "caminho": "https://preset.ppa.com.br/agility123/"
}
```

Expected: `200` and `{"id":1234,"status":1,"message":[]}`. The reply comes right after the download. The console then shows the preset content and the simulated UART action (from `uart_task`).

### 2. Poll the status

- Method: `GET`
- URL: `http://{IP}/status`
- Header: `X-API-Key`

Expected: `status` 1 for about 5 s after the start, then 2. Before any run: `{"id":0,"status":0,"message":[]}`.

### 3. Error cases to try

| Test | How | Expected |
|------|-----|----------|
| Wrong or missing key | Remove or change `X-API-Key` | `401`, empty body |
| Invalid JSON | Send `{ "id": 1,` | `400`, status object, `status: 3` |
| Missing `id` | Remove the field | `400` |
| Path traversal | `"cliente": "../x"` | `400` |
| Busy | Send a second `POST` before `/status` shows 2 (use a long-running preset or shorten the wait between sends) | `409` with the current run's status object |
| Preset not found | Use a `caminho` where none of the 3 files exist | `404`, one message per tried URL |
| Download error | Use an unreachable host | `500`, one message per tried URL |
| Invalid hex | Serve an `preset.conf` with non-hex text or odd length | `500` |

Tip: to test without the real preset server, host an `preset.conf` (for example `00112233AABBCCDD`) on any local HTTP server, such as `python -m http.server 8000` in a folder, and use `"caminho": "http://{PC_IP}:8000/"`.
