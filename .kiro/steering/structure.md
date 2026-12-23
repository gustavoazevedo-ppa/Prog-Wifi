# Project structure

```
CMakeLists.txt          Project root (project name prog_wifi, PROJECT_VER)
partitions.csv          Flash / OTA partition table
sdkconfig*              Config (edit the .defaults files, not sdkconfig)
.clang-format           C formatter config (K&R, Linux variant), used by format-on-save
.git-blame-ignore-revs  Formatting-only commits skipped by git blame (git config blame.ignoreRevsFile .git-blame-ignore-revs)
.githooks/              pre-commit: refuses unformatted staged C files (git config core.hooksPath .githooks)
.gitattributes          Keeps .githooks/* at LF line endings
dependencies.lock       Component Manager lock file
main/                   Application component
components/enc28j60/    Vendored, patched Ethernet driver (see enc28j60-vendored.md)
managed_components/     Downloaded by Component Manager; do not edit
patches/                Numbered diffs of enc28j60 fixes + PR_DRAFTS.md
scripts/                build.ps1, idf_env.ps1 (always build through these), format.ps1 (clang-format fix / -Check)
tests/                  Host unit tests for the pure-C modules (run_host_tests.ps1)
docs/                   API specs, selector / connect protocols, bridge design, jig architecture (`jiga-architecture.md`), open questions, capture analysis script, hardware PDFs
cert/                   AWS certificates and keys (secrets)
build/                  Build output (generated)
.kiro/steering/         Steering files
.kiro/hooks/            Agent hooks (update-foundation-steering keeps product/tech/structure.md current)
```

## main/ modules

| Module | Role |
|---|---|
| `main.c` | `app_main`: boot sequence, status LED task, boot health timer |
| `wifi_manager` | Wi-Fi station init, credentials stored in NVS, can be disabled with `WIFI_ENABLED` |
| `ethernet_manager` | ENC28J60 init, link state, DHCP (AutoIP fallback) or static addressing (`ethernet_get_config` / `ethernet_set_config`, NVS namespace `eth`, absent = DHCP), can be disabled with `ETHERNET_ENABLED` |
| `eth_netcfg`, `ip_editor` | Ethernet address config validation / parse / format / defaults / tag, and the 12-digit IP editor for the selector menu (pure C, host tests in `tests/`) |
| `nvs_schema` | NVS schema version check, boot-loop protection, boot/panic counters |
| `ota_button` | Physical button recovery / OTA, manifest check, decrypt of pre-encrypted images, NVS format |
| `preset_server` | HTTP server: `POST /iniciar`, `GET /status`, preset download (hex preset or raw-text `#` macro file, both kept in the 2 KB scratchpad), run history |
| `admin_api` | `/admin/*` endpoints, registered on the same httpd server (including `POST /admin/preset`, which uploads a preset or macro file, and `GET` / `POST /admin/network`, the Ethernet addressing config) |
| `http_log` | Request logging wrappers around `esp_http_server` |
| `log_server` | TCP log console (port 2323), opened for a limited window on request; read-only except the keys `t` (selector frame tap on / off, off again on disconnect) and `r` (skip repeated tap frames) |
| `selector_wire`, `selector_keys`, `selector_macro` | Selector protocol framer / codec, key edge helper, and macro file validator / encoder / script iterator and the `//` inline comment stripper used on downloaded preset and macro files (pure C, no ESP-IDF dependency) |
| `selector_port` | One UART per instance: UART2 plays the selector toward the central (GPIO17 TX, GPIO16 RX), UART1 plays the host toward the real selector (GPIO25 TX, GPIO26 RX) |
| `selector_bridge` | Queues, bridge task and translator contract (including the panel reply gate, replies reported with the frame's message, and drop events); drop counters and frame tap |
| `selector_tr_menu` | Translator: Prog menu (project / version, `[ENTER CENTRAL]` / `[RECORD MACRO]` / `[REPLAY MACRO]` / `[START TEST]` entries (`[START TEST]` calls `preset_server_menu_test_start()`), Wi-Fi / Ethernet IP and MAC pages, the Ethernet IP page shows the DHCP / AUTOIP / STATIC tag, PLUS (or OK on a 5-key selector) on it opens the Ethernet network edit session) with the reply gate closed, central screens pass through after `[ENTER CENTRAL]`; records macros (`[RECORD MACRO]`), `[REPLAY MACRO]` replays the stored macro (also used by `/iniciar` runs, result reported through `preset_server_macro_run_finish()`); while the menu is transparent, a claim in `preset_server` (`preset_server_selector_claim()`) makes `/iniciar` answer 409 |
| `jiga_wire`, `jiga_run`, `jiga_pop`, `jiga_triflex`, `jiga_models` | Jig test core (pure C, host tests in `tests/`, run `.\tests\run_host_tests.ps1`): Pop request / response framer, table-driven Pop step sequencer (Legero, Hibrida / Axis, SP; shared run types in `jiga_run`), table-driven Triflex step sequencer `jiga_triflex` (Full Range, Connect, Facility and Facility Axis: ready phase, position windows, encoder watchdog; Facility and Facility Axis share one test with id 'L') (safe-stop on every exit, `JIGA_MS_PER_U` is a rough estimate (5 ms) to calibrate), and the pop-up text / produto to model and test tables (`JIGA_PRODUTO_CHECK_ENABLED`, default 0: when 1 a produto that disagrees with the pop-up model refuses the run) |
| `jiga_link` | High priority task that owns UART2 during a jig run: lockstep requests, suspends the bridge's panel port (`selector_bridge_suspend_central()`) and resumes it after the run. Started by `POST /iniciar` with an empty `caminho`; the pop-up from `selector_tr_menu_popup()` picks the model, an unknown pop-up refuses the run (status 3, message) |
| `encoder_input` | External quadrature encoder on PCNT (ENCA GPIO36, ENCB GPIO39, X4, 1 us glitch filter). Stub: init at boot plus raw 16-bit count read / clear; no overflow accumulation, speed or comparison with the central yet. Not bench-validated |
| `device_info.h` | Device identification constants |
| `index.html` | Static device-info page, embedded in flash |
| `ota_decrypt_priv.pem` | Embedded OTA decryption key (secret) |

## Adding a module

1. Create `main/<name>.c` and `main/<name>.h`.
2. Add the `.c` to `SRCS` in `main/CMakeLists.txt`, plus any needed components.
3. Wire its init into `app_main()` in the right place of the boot sequence.
4. Build with `.\scripts\build.ps1` and confirm `Project build complete.`

## Related steering

- `build.md`: how to build and verify.
- `enc28j60-vendored.md`: rules for the vendored driver.
- `product.md`, `tech.md`: purpose, stack and conventions.
