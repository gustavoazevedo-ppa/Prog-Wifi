# Open questions

Everything still unanswered about the selector bridge and the master-mode (connect) protocol,
in one place. Items were collected from `selector-bridge-design.md` (sections 11 and 12),
`connect-protocol.md` (section 5) and `selector-protocol.md` (section 8), plus decisions that
came up later. Those documents now point here, so this is the only list to update.

How to read it:
- **Blocks** says what the answer changes. "Nothing now" means the current build does not depend on it.
- **How** says how to find the answer.
- Resolved items are logged at the end, so they are not asked again.

The frame tap (`selector_bridge_set_tap(true)`) is the main instrument for the bench items. It is
off by default. On the log console (port 2323) press `t` to turn it on and off (it is off again when
the client disconnects) and `r` to show or skip repeated frames. There is no HTTP switch yet (see D4).

---

## A. Selector, on the bench with the real selector

| ID | Question | Blocks | How |
|---|---|---|---|
| S3 | Partly answered: the reply arrives about 60 ms after the screen frame is queued and about 30 ms after a poll (log resolution 10 ms), so the selector adds roughly 10 to 20 ms to the time on the wire. Still open: the exact latency (reply timeout is 80 ms, so the margin is about 20 ms) and whether the selector has a no-host timeout (blank screen, reset). | The defaults: reply timeout 80 ms, link timeout 500 ms. | Measure with the Saleae. Stop the host and watch the selector. |
| S4 | Does a short `'S'` frame clear the rest of the screen, or leave the old text? The decoder assumes it overwrites only the first characters. | Handling of short `S` frames sent by a central. | Send a short frame after a full one and look. |
| S6 | Is the backlight command `'L'` implemented? It appears only in the Word document. | Any translator that dims the backlight. | Send `'L'` and look. |
| S7 | Beep `'B'`: units of the on / off values (1 ms per the document). The reply carries key state like every reply (F3, resolved). | Translators that generate beeps. | Send a beep and measure. |
| S8 | Does the selector's package bond out the pins used for UART (P0.6 / P0.7)? | Probably moot, the hardware works. | Confirm with the board schematic. |
| S9 | Reference only: is the alarm's tick really 1 ms, and how does its `UART_Transmit()` behave? | Nothing now. | Alarm source. |

## B. Central, on the bench with a real central

| ID | Question | Blocks | How |
|---|---|---|---|
| C1 | Which functions does each central send (`'?'`, `'B'`, `'L'`, short or full `'S'`), and what is its reply deadline? | Reply timing of the panel port, decode of unusual frames. | Tap on the UART2 side, per central model. |
| C4 | Does a central that sends the `0x51` tail work through the bridge now that the panel port echoes the tail? Built, not yet tested on a real `0x51` central. | The tail echo (a capture of the central and of the Prog's reply would also show what the real selector answers when it is addressed with `0x51`). | Connect a `0x51` central, check the Saleae capture of UART2 and the menu. |
| C5 | Is the 10 ms reply delay (`CENTRAL_REPLY_DELAY_MS`) right? It is longer than the real selector (3 to 4 ms) and was chosen for centrals that need a gap; the central's reply deadline is not measured. | Reply timing toward every central (too long may make a central time out, too short may be ignored). | Try it on each central family; measure the deadline with the Saleae (C1). |

## C. Master mode (central firmware team, or a capture)

| ID | Question | Blocks | How |
|---|---|---|---|
| M1 | What are the values of the `R` result byte, and how is an error reported? Any value counts as success for now. | Error reporting of the save preset operation. | Central firmware team. |
| M2 | Is the Infos request needed in every session before `V` and `R`, or only to enter slave mode? | The save and read sequences. | Central firmware team, or try. |
| M3 | What resets the central's slave-mode timeout (any valid frame, or only some)? And its value per product (500 to 1500 ms)? | Keepalive rules; the revert wait limit (1500 ms plus a margin). | Central firmware team. |
| M4 | What is the format of the 2 KB preset extension (new command or extension of `R`, single or multiple frames)? | Anything above 249 bytes. | Central firmware team, in progress on their side. |
| M11 | Does the same tail rule (use the tail of the central's own frames) hold for the protected variant (start byte `0x5A`)? | Master mode on protected centrals. | Central firmware team, or a capture. |
| M6 | How does the Prog pick the plain or the protected variant for a given central? Current guess: try plain, then protected, and remember it. | Entering master mode on protected centrals. | Central firmware team, or per-model list. |
| M7 | Is the preset file exactly the data field of `R`, with no header or checksum to strip? Assumed yes ("send it raw"). | Save preset. | Stinger side: compare a file with a `V` read from the same central. |
| M8 | Are the `'C'` command numbers the same on every central, and does every central implement every command? | Commands from the Prog. | Central firmware team. |
| M9 | In the `'H'` reply, which byte holds which group of accessories and failures bits? | Showing status. | Compare with a central in a known state. |
| M10 | TX backup row of the spreadsheet: request length 6 with a note, or length 8 with a zero index as in the old code? | Nothing now, TX backup is out of scope. | Bench, if it is ever needed. |

## D. Decisions to confirm on the first run

| ID | Question | Notes |
|---|---|---|
| D3 | How to expose the frame tap and the bridge counters: an admin endpoint, a build option, or both? Counters could also go into `/info`. | Needed for the bench items above. Nothing is decided. |
| D4 | The endpoints for reading a config from a reference central (`POST /admin/central/read`, `GET /admin/central/config`) are proposals. | Confirm names and format before building them. |

## E. Stinger side

The unknowns about the Stinger's HTTP client, polling interval and `preset.conf` details are
listed in `preset-api-spec.md` ("Still unknown (Stinger side)").

## F. Macros (design in `selector-bridge-design.md` section 7c)

Nothing open. The answered questions are under Resolved, and a known issue is noted in the design (section 7c, Replay).

## G. Jig protocol (central firmware team, or a capture)
Base for porting the jig test (`jiga-protocol.md`). Not implemented yet. The jig test runs on the same central UART (UART2) as the selector bridge, so it cannot run at the same time as the bridge.
| ID | Question | Blocks | How |
|---|---|---|---|
| J1 | What is the timeout, per product, after which the central reverts to master mode when the jig stops requesting, and what restarts it (any valid request or only some)? For the connect protocol the timeout is 500 to 1500 ms (M3). | The longest gap the test link may have; the priority and period of the link task. | Central firmware team, or stop the requests and measure with the Saleae. | **Implementation status:** the jig link repeats the last request every 100 ms (`RETX_MS` in `jiga_link.c`, a guess) and sends no gap; the test needs no timing from this answer until it is measured.
| J2 | If the timeout happens while a motor command is active, does the motor stop or keep the last command? | Whether a stalled Prog is a hazard; the stop-on-every-exit rule. | Central firmware team. | **Implementation status:** the safe-stop sequence (CMD1=2, then 11) is sent on every exit, so the motor is stopped whatever the answer.
| J3 | Does the central accept jig requests at any time while it is in master mode, or only in a window after power-up? | Whether the Prog needs to control the central's power or reset on the line. | Central firmware team, or a capture of a jig run. | **Implementation status:** not needed by the code (the Prog takes the line and sends requests at once); TODO(J5) in `jiga_link.c`. Needs the bench check.
| J5 | The jig protocol shares the central UART (UART2) with the selector dialect. How does the Prog hand the link over cleanly: what the central sends while it switches from master to slave mode, and what the real selector (UART1) sees meanwhile? | Design of the jig task and its coexistence with the bridge (see `selector-bridge-design.md` section 3). | Bench capture of a jig run with the Saleae, central firmware team. | **Implementation status:** straightforward handover: the panel port is parked (`selector_bridge_suspend_central()`), the UART2 driver stays installed, the jig requests go out at once; after the run the Prog is mute, the bridge resumes with its gate closed. Unconfirmed: bytes the central sends while switching, and selector start-screen frames mixing with jig responses on the RX line (the parser resyncs on 0x7E). TODO(J5) in `jiga_link.c`.
---
| J6 | Calibrate `JIGA_MS_PER_U` (real ms per wait unit U, one cycle is about 4150 U; the value is 5, from a rough observation of about 1 min for a Legero run on the original jig, not measured) and with it the total-run limit the total-run limit computed in `jiga_pop_init()`. | Real hold times of the Legero sequence; today the run does not wait long enough on a real jig. | Bench: time one cycle of the original jig with the Saleae, or run the Prog test and compare. |
| J8 | Agility Cancela V1.3-V1.6: what is the jig test? There is no study note and the original jig never dispatches the Cancela (`jiga-protocol.md` section 6.6, point 14 of section 7). The Prog recognises the pop-up (V1.3 to V1.6) and refuses the run with `model CANCELA_V1: jig test not implemented yet (stub)` (status 3, message); no motor command is sent. TODO(J8) in `jiga_models.c`. | Any Cancela jig run. | Product team / original jig authors: sequence, CMD2, encoder check. |
| J9 | Agility Hibrida V1.4-V1.7 and Axis V1.0-V1.2: (a) the original table lists Axis V1.1 twice and omits V1.2; the Prog assumes V1.2 exists and runs it with the Axis test, V1.3 stays refused. (b) The Prog sends CMD2 = 0 in every request and in the safe stop; the original does not set CMD2 for these dispatches and inherits whatever the previous test left, 0 is the clean value. Not bench-validated. | Whether an Axis V1.2 unit exists; whether a Hibrida / Axis central needs a non-zero CMD2. | Product team (versions); bench run on a Hibrida and an Axis central. |
| J10 | Agility SP V1.0-V1.3: (a) does the SP have an encoder? The original does no encoder check and has no fail path; the Prog also never checks the encoder, so a unit that never moves the encoder passes when it answers OK to the final config. The Prog adds only the response timeout, the total limit and the final OK check. (b) CMD2 = 0 in every request and in the safe stop; the original inherits CMD2 from the previous test. Not bench-validated. | Whether an SP with a dead encoder or motor can pass; whether an SP central needs a non-zero CMD2. | Product team (does the SP have an encoder); bench run on an SP central. |
| J11 | Triflex Full Range (set 10, id 'C'): (a) the position windows (START 50..150, STOP 700..900, RETURN 500..600, END 10..100 on side A, mirrored near 65535 on side B) are copied from the original; the table is `s_windows` in `jiga_triflex.c`. (b) Deliberate deviation: the side marks (START marks the side, STOP and RETURN require it) are cleared at the start of every cycle, the original never clears them. (c) The original waits forever for a window; the Prog fails with `encoder did not reach the expected position window in time` after `JIGA_TRIFLEX_WINDOW_TIMEOUT_MS` (10000, placeholder, TODO(J11)) past the 254 U hold. (d) The Prog adds a watchdog on every row that commands the motor (encoder unchanged for 5 s, `encoder not changing with the motor on`), and a ready phase of 2000 ms with CmdJiga 0 after the first response. (e) Row hold 254 U is scaled by `JIGA_MS_PER_U` (J6). Host tests only (simulated product), not bench-validated. | Any Full Range jig run on real hardware. | Bench with a Full Range unit: log the encoder per row, check the windows on both sides, set the window timeout. |
| J12 | Triflex Connect (set 20, id 'C', CmdJiga rows 0x04 0x0C 0x00 0x10 0x18 0x00 0x00): the original uses set 20 on its banner path and set 10 on its probe path, and its comment says set 10 makes the Connect stop answering when HIGHsp turns on. The Prog selects by pop-up, so it uses the banner path (set 20). In set 20 the HIGHsp bit is the reverse direction (the sets mirror each other); the original watchdog does not count that row as motor, the Prog does. Windows and timeouts are those of J11. (b) Unverified bit combination: the STOP-guard row sends `CMD_FWR | CMD_REV` (0x0C), which in set 10 would mean both directions at once; in set 20 the Prog reads it as the fast forward because the sets are mirrored (review issue 7). Do not enable it on a motor before the bench confirms it. (c) The response id is not matched to the request id: `triflex_id_ok` accepts `'C'`, `'L'`, `'P'` and 0x00 whatever the test, so a `'C'` reply would be taken during an `'L'` run (review issue 6). Check on the bench whether a unit can answer with another id, then constrain the parser per test. Host tests only, not bench-validated. | Any Connect jig run on real hardware. | Bench with a Connect unit: confirm it answers through all 7 rows, that the reverse rows move the encoder as the windows expect, that 0x0C is the fast forward, and which response ids appear. Budget: if a run on a healthy unit does not pass after 3 attempts, stop and report what was tried and the failure reasons before changing the table, windows or id check. |
| J13 | Triflex Facility and Facility Axis (set 20, id 'L', same table as the Connect, one test `JIGA_TEST_FACILITY` for both models `FACILITY` and `FACILITY_AXIS`): (a) The Axis answers with 19 bytes; the original comments say its response id may be 'P', but the original code accepts only 'L', 'C' and 0x00. The Prog parser accepts 'P' as a deliberate deviation (checksum and stop byte still protect); requests always carry 'L'. (b) In set 20 the HIGHsp bit (0x10) is the reverse direction, so the Prog treats that row as motor in the watchdog (the original does not). Reverse reading from the mirrored sets, not bench-verified. (c) The Facility Axis pop-up text `TRIFLEX FACILITY AXIS` is unconfirmed (only the cleaned banner `STriflex Facility Axis` is cited in a comment); its row sits before `TRIFLEX FACILITY` because the first prefix match wins. A banner cut after `TRIFLEX FACILITY` resolves to FACILITY, which runs the same test. (d) The produto check compares tests, not models, when both models are in one family and run one test: a produto listed as FACILITY is accepted when the pop-up says FACILITY_AXIS and the reverse (same for Agility Hibrida and Axis); any other disagreement is still refused. The pop-up match is a prefix that ends at the end of the text or before a space. (e) The same unverified items as J12 apply: the 0x0C row in set 20 (issue 7) and the response id not being matched to the request id, with `'P'` accepted for every test (issue 6). Windows and timeouts are those of J11. Host tests only, not bench-validated. | Any Facility or Facility Axis jig run on real hardware. | Bench with a Facility and a Facility Axis unit: confirm the response id and length, the pop-up text, that 0x0C is the fast forward, and that the reverse rows move the encoder as the windows expect. Budget: after 3 failed attempts on a healthy unit, stop and report what was tried and why it failed before changing the table, windows or id check. |
| J7 | Handover details of the jig run: how long the central needs to leave jig mode after the last request (J1), and whether the selector menu on the central side needs a reset after the run (the menu recaptures the pop-up by itself once the central is back). | Time between runs; the next `/iniciar` may find the central not ready. | Bench. |

## H. Ethernet addressing (bench only)
DHCP with AutoIP fallback (3 tries) and a user-configurable static address, Ethernet only (Wi-Fi also gets AutoIP, see H7). Implemented and host-tested, not bench-validated. Design and behavior: `preset-api-spec.md` ("Admin endpoints", `/admin/network`) and `selector-bridge-design.md` (network pages).
| ID | Question | Blocks | How |
|---|---|---|---|
| H1 | Do the AutoIP probes and ARP announcements (broadcast, sender 0.0.0.0) leave and arrive correctly through the ENC28J60 receive path (vendored driver, filters)? | AutoIP on the real hardware; the ACD conflict detection. | Bench with no DHCP server: Wireshark or a second host on the cable, check the probes and the 169.254.x.y address; ping it. |
| H2 | When a DHCP lease arrives while the unit holds an AutoIP address, is the address replaced cleanly, and do the HTTP server, the log console and open sockets survive the change? | Reaching the unit after the DHCP server appears late. | Bench: boot without a DHCP server, start one, watch the IP on the selector and `GET /info`. |
| H3 | Behavior mid-run: what do the `POST /iniciar` fetches and the Stinger's `GET /status` polls do when the Ethernet address changes? Apply is refused while a run is active, but a lease can still change. | A run on a link that renumbers. | Bench: start a run, change the lease or unplug and replug the cable. |
| H4 | Static mode: apply order at boot (after `esp_eth_start`), and switching static to DHCP at runtime (DHCP client restart, DNS cleared). | A unit that keeps a stale address or DNS after the switch. | Bench: set static through `/admin/network` and the menu, reboot, then back to DHCP, check `GET /admin/network` and `GET /info`. |
| H5 | Does `dhcp_stop` also stop AutoIP in coop mode? The lwIP source (`dhcp.c` near line 1402) says yes. | A stale link-local address after a switch to static. | Bench, same test as H4. |
| H6 | Boot time with the ACD check and 5 DHCP tries before AutoIP starts. | How long until a unit with no DHCP server is reachable. | Bench: measure from power-up to the first answer on the AutoIP address. |
| H7 | Wi-Fi with AutoIP: `wifi_init_sta` no longer waits for the fail event. The DNS servers are global (one set shared by Wi-Fi and Ethernet): does a static Ethernet DNS disturb Wi-Fi name resolution (OTA, preset host)? | Wi-Fi boot behavior; DNS on a dual-interface unit. | Bench with both interfaces up and a static Ethernet DNS. |
| H8 | LED behavior on a link-local address: the ETH LED turns on with an AutoIP address (accepted, see decision 9 of the plan). Is it what the field wants? | LED meaning. | Look at it on the bench; product decision. |
| H9 | Usability of the digit editor on the selector: blink visibility, key repeat on a held PLUS or MINUS, the 30 s idle cancel, the `/24` mask page layout. | Menu ergonomics. | Bench with the real selector and LCD. |
## Resolved

| Item | Answer |
|---|---|
| ESP32 module | ESP32-WROOM-32D, no PSRAM, GPIO16 / 17 are free |
| Underscore in `PROG_WIFI` | Renders correctly on the selector |
| S2: pulse bits and short taps | The pulse bits are a "last edge" indicator, redundant with the level, and do not record a tap that falls between two polls (Saleae capture, 46 presses, none of the 9 invisible ones left a trace). At a 100 ms poll only 65% of presses were reported. The host port now polls keys about every 40 ms (see `selector-protocol.md` section 4) |
| S3: reply latency and no-host timeout | The reply starts 2.9 to 4.2 ms after the host frame ends (median 3.5 ms). The selector has no no-host timeout: a screen stays on forever (project owner). The host port still refreshes the screen every 1 s |
| S5: unsolicited frames | None seen: no reply without a host frame, and both lines silent for the first 7.8 s of the capture |
| D6: hold a short tap for the central | Decided: leave the central path as a direct connection would behave (no latch). Only the Prog menu gets the faster key poll. Revisit after the real-central test (C2): if quick taps on the central's menus feel missed, the preferred fix is a queue that delivers each tap in its own reply, not a simple latch (a latch could merge taps of different keys into a false chord, for example the alarm's `+` and `-` factory-reset sequence) |
| Selector key debounce | A press needs about 20 to 30 ms of contact, a release is reported at once (Saleae capture, inferred) |
| Reply to the poll `'?'` | The selector echoes `'?'` and carries the key state, like the reply to `'S'` |
| D1: do polls count as "the central is talking"? | Closed. The standard is that a central sends its initial screen indefinitely until the selector replies, so polls are not the case to handle. The menu keeps taking the screen on any valid frame (phase 1 only. The macro design replaces this with the explicit `[ENTER CENTRAL]` entry, see `selector-bridge-design.md` section 7c) |
| D5: reply to the central with no selector connected | Keep replying (with idle keys). The central proceeds to its menu and a central can be tested without a selector |
| M5: splash text pattern | It has no stable pattern across models and firmware, so it is not parsed. Revert detection uses the first valid selector-dialect frame from the central. Product identification comes from the Stinger (`produto` in `POST /iniciar`) |
| C3: central with no selector present | The central keeps sending its initial screen (model and firmware version, a `'S'` frame) until a reply from the selector arrives. It then waits a short delay and shows the first page of its menu. It does not fall back to polls |
| S1: OK / SEL key mapping | Data1 bit 7 = `OK`, bit 4 = `SEL`, as in the header struct (the Word document had them swapped). Some selectors label them `<-` (OK) and `->` (SEL). The firmware now calls them `LEFT` (bit 7) and `RIGHT` (bit 4). The menu navigates with them |
| Ethernet MAC on the menu | Same derivation as the Ethernet manager (`ethernet_get_mac()`) |
| J4: which Prog UART reaches the product's jig port? | UART2 (GPIO17 / 16), the same central UART the selector bridge uses (project owner). The selector, jig and connect dialects share this one link, one at a time, and the central chooses the mode (master = selector dialect, slave = jig or connect). No extra hardware is needed. A jig run has to take the panel port from the bridge, see J5 |
| UART map | UART1 selector (GPIO25 / 26), UART2 central (GPIO17 / 16), hardware wired |
| Stop byte | Accept `0x81` and `0x51`. Toward the real selector send `0x81` (it accepts both, confirmed). Toward the central, echo the tail of the frame being answered, per frame (implemented in the panel port); master mode will use the tail of the central's own frames |
| What puts the central in slave mode | The Infos request (`'I'`, ID 2), sent in place of a reply |
| Reliability of `I` reply bytes | Not reliable, not used to identify the central (nor is the splash text, see M5) |
| Config block layout | Opaque. Field names in the old struct are unreliable and fields are reused across models |
| Reading before writing | Not needed |
| `R` result codes | Any code counts as success for now |
| Write wear | Not a concern, the central avoids repeated identical writes and levels wear |
| Central type `0xFF` GPIO mode, TX backup / restore | Out of scope |
| Master-mode source files | Kept in another repository, extracted into `connect-protocol.md` |
| D2: is the 3 s silence rule right in practice? | Yes (bench). `CENTRAL_SILENCE_MS` stays at 3000, now the presence threshold. `CENTRAL_KEY_IDLE_MS` (3 s with no key pressed, restarted by a held key) was added for macros |
| F1: central behavior when the Prog stops replying | On the bench central (`POP CONNECT/V0.1`) it repeats its start screen about every 1 s (1.09 s measured) and shows it again after about 1 s without communication. Other models may take longer, but certainly under 5 s, so `POPUP_RESET_WAIT_MS` (5000) stays. The 3 s presence threshold still has to exceed the retry interval of every model |
| F2: pop-up capture rule | Confirmed OK on the bench: first screen when the central goes from absent to present (boot included), or after an exit the first screen that differs from the last one forwarded |
| F4: central poll rate | Steady, so counting polls for macro timing is valid. Wait-for-screen is not needed for now |
| F8: does the 3 s key idle time get in the way while recording? | No (bench). Keep `CENTRAL_KEY_IDLE_MS` at 3000 |
| F3: do the replies to `'B'` and `'L'` carry key state? | Yes (project owner): every reply carries the pressed keys in its payload, so every reply the panel port sends counts as a poll for macros, whatever the function. Macros recorded before that change were counted the old way and must be recorded again |
| F5: press and release length each central needs | Varies per central. Not a concern for recorded macros, because the macro holds the values seen on the central it was recorded on. Only hand-edited macros need care |
| F6: does the central finish its last operation during the trailing wait? | Yes (project owner) |
| F7: which dropped-frame reasons fail a replay? | Bad size, bad stop byte, bad checksum, bad length and a frame cut off by the partial timeout fail it (`selector_drop_is_corruption()`). A frame for another id and an unknown function (jig / BLE) do not. Drop events are sent only while a replay runs; a drop whose event the bridge queue did not accept stays pending and is sent again. Bench-tested OK. Known issue noted in `selector-bridge-design.md` 7c: a decode drop reported at the end of a panel pass can be hidden behind a success |
| Version marker in the macro format | Decided: none. A change in what the syntax means (as the F3 poll count did) is handled by recording the macros again. Unknown tokens are still rejected, so new token types stay safe for old firmware |
| C2: does the central tolerate replies built from cached keys instead of live key state? | Yes: the central menus were operated through the bridge on the bench |
| F9: `POST /iniciar` refused with 409 while the Prog is in transparent mode, for every run | Decided by the project owner and bench-tested: every run is refused with 409 while the menu is transparent or replaying a macro from the menu |
| Timeout reverts the central to master mode | Confirmed (project owner): a timeout on the jig protocol or on the connect protocol returns the central to master mode (selector dialect). There is no return command. The Prog has to keep talking during a session. The timeout values are still open (M3, J1) |
| J3 (part): is the jig banner the start screen? | Yes (project owner): the banner the jig listens for is the central's start screen (the "pop-up" in the Prog code), a selector `'S'` frame repeated until the selector replies. On a valid selector reply the central moves to its first menu entry |
