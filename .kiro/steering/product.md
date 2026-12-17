# Product overview

Firmware for the **Modulo WiFi Infinity S** ("Prog"), an ESP32 network module. Project name in CMake: `prog_wifi`; build artifact: `prog_wifi.bin`.

## What it does

- Receives commands over HTTP on the local network (Wi-Fi station and Ethernet via ENC28J60, independently).
- Is driven by the **Stinger**, a custom ERP on TOTVS Protheus (ADVPL). The Stinger sends `POST /iniciar` with product info and a base path. The Prog fetches a preset config file (with a fallback order); with no base path it runs the test without a preset or macro and clears the one in memory. Then the Stinger polls `GET /status` until the run ends.
- Runs the jig test of the families below on a device under test through the jig UART protocol when `POST /iniciar` has an empty `caminho` (`jiga_*` modules, `docs/jiga-protocol.md`). The central's start-screen pop-up selects the model and test; an unknown pop-up is refused (status 3, message). Result: PASS -> status 2, FAIL or timeout -> status 3 with a short reason. `JIGA_PRODUTO_CHECK_ENABLED` (default 0) cross-checks the produto code against the pop-up model; an unlisted produto only adds a note. Not bench-validated (open questions J1, J2, J3, J5, J6, J8 to J13). Families that run: Agility Legero, Hibrida, Axis, SP (Pop framer) and Triflex Full Range, Connect, Facility, Facility Axis (Triflex framer, ids 'C' and 'L'). Cancela is a recognised stub (refused, no motor command). The connect protocol toward the central and other items stay unimplemented; actions toward the central for them are only logged. It will run on the same central UART (UART2) the selector bridge uses, so a test and the bridge never use the link at the same time.
- Sits between a product's central (DUT) and a "selector" (XMC1100 board with 16x2 LCD, 4 keys plus a center OK key on the modified variant, buzzer) through two UARTs, forwarding the selector protocol transparently. By default it shows its own menu on the selector (project / version, `[ENTER CENTRAL]` / `[RECORD MACRO]` / `[REPLAY MACRO]` / `[START TEST]` (the jig run of `POST /iniciar` with an empty `caminho`, started from the menu, result page TEST OK / TEST FAIL), IP and MAC pages, navigated with the keys) and keeps the central waiting on its start screen; `[ENTER CENTRAL]` hands the selector to the central. Implemented as the selector bridge (`selector_*` modules); bench-tested on a real central and selector. Master-mode commands toward the central (save preset) are designed, not implemented. Macros: recording the user's key presses on the central, storing a macro file served through the `/iniciar` hook, and replaying it (menu entry or `/iniciar` run, result on `/status`) are implemented and bench-tested, see `docs/selector-bridge-design.md` section 7c.

- Exposes admin endpoints (`/admin/*`), a static device-info page (`index.html`) and a remote log console (TCP port 2323, opened on request for a limited window; read-only except the keys `t` / `r` that toggle the selector frame tap, which is always off again on disconnect).
- Ethernet addressing: DHCP by default (also after a flash format), with AutoIP (169.254.x.y, 5 DHCP tries first) when no server answers, or a user-set static IP / mask / gateway / DNS. Set through GET / POST /admin/network (web page section "Ethernet network") or the selector menu (PLUS, or OK on a 5-key selector, on the Ethernet IP page, which shows the source (DHCP / AUTOIP / STATIC)). Wi-Fi always uses DHCP (AutoIP as fallback). Not bench-validated (open questions H1 to H9).
- Updates itself via OTA from a button or remotely. Firmware images are pre-encrypted (RSA-3072 wrapped), served from a public S3 bucket.

## Reliability expectations

- Units are deployed in the field. A bad update or corrupted NVS must self-recover (OTA rollback, NVS schema check, boot-loop protection).
- A unit booted without a cable must not lose a good update on its next reset, so firmware validation is gated on the HTTP server running, not on getting an IP.

## Reference docs (source of truth for protocols)

- `docs/preset-api-spec.md`: preset / test start API (endpoints, payloads, auth, forgiving input rules).
- `docs/stinger-api-iniciar-status.md`: `/iniciar` and `/status` details.
- `docs/selector-protocol.md`: selector UART protocol (parts marked **[inferred]** or **[unverified]** need hardware confirmation).
- `docs/selector-bridge-design.md`: design and status of the selector bridge (phase 1 implemented; master mode is design only).
- `docs/analyze_selector_capture.py` and `docs/digital.csv`: Saleae capture of the selector link (host, replies, key contacts) and the script that decodes it (frames, timing, key behavior).
- `docs/open-questions.md`: every open question about the selector bridge, master mode and the jig protocol (bench checks, central firmware team items, decisions), plus the resolved ones.
- `docs/connect-protocol.md`: master-mode protocol toward the central (read / save config, encrypted variant), extracted from sources kept in another repo. Not implemented yet.
- `docs/jiga-protocol.md`, `docs/jiga-state-machine.md`: UART protocol of the maintenance test jig (XMC1100 firmware in `docs/TesteProgManutencao/`, a separate nested repo), family detection and per-family test state machines, in Portuguese. Base of the jig function ported into this firmware (implemented, not bench-validated; design in `docs/jiga-architecture.md`). One study note per family: `docs/jiga-familia-*.md` (full-range, connect, facility, pop-legero, agility-hibrida-axis, agility-sp).
- `docs/MA00476 - MODULO WIFI INFINITY S V1.3.pdf`, `docs/Novo Prog.pdf`: hardware manual and requirements.

## Language

Docs and some source comments mix English and Portuguese. Endpoint and field names from the Stinger (`iniciar`, `produto`, `cliente`, `estado`, `caminho`) stay in Portuguese. Write new code and comments in English.
