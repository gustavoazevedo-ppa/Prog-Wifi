# Jig test: architecture

Overview of the jig test as ported into the Prog firmware: what the modules do, how a run flows
from `POST /iniciar` to `GET /status`, which tables to edit to add a produto, a pop-up version, a
model or a test, and what is still unverified on hardware.

Protocol and original-jig references (Portuguese): `docs/jiga-protocol.md` (frames, section 8 is
the port), `docs/jiga-state-machine.md`, and one study note per family, `docs/jiga-familia-*.md`.
Open items: `docs/open-questions.md` section G (J1 to J13).

Status: every family listed in section 5 is implemented and passes the host tests (452 checks, both
values of `JIGA_PRODUTO_CHECK_ENABLED`). Nothing has been run against a real product. The link task
(`jiga_link.c`) has no host test.

---

## 1. Purpose and scope

The jig test replaces the maintenance jig (an XMC1100 board) with the Prog. The Stinger starts it with
`POST /iniciar` and an empty `caminho`. The Prog reads the model from the central's start-screen
pop-up, drives the product over the central UART (UART2, 9600 8N1) with the jig protocol, and reports
PASS (status 2) or FAIL (status 3 with a short reason) on `GET /status`.

In scope: Agility Legero, Hibrida, Axis, SP (Pop framer) and Triflex Full Range, Connect, Facility,
Facility Axis (Triflex framer). Agility Cancela is recognised and refused (stub, J8).

Out of scope: the connect (master-mode) protocol toward the central, and any change to the
`/iniciar` and `/status` contract. A jig run and the selector bridge never use UART2 together.

---

## 2. Module map

All modules are in `main/`. The pure C ones have no ESP-IDF dependency and are host tested.

| Module | Pure C | Role |
|---|---|---|
| `jiga_run.h/.c` | yes | Types shared by the steppers and the link: `jiga_test_t`, `jiga_run_t`, `jiga_fail_t`, `jiga_request_t`, `jiga_out_t`, `JIGA_MS_PER_U`, `JIGA_TOTAL_MARGIN_MS`, `jiga_fail_str()` (failure texts). |
| `jiga_wire.h/.c` | yes | Frame builders and the response parser per family (`jiga_family_t`: `JIGA_FAMILY_POP`, `JIGA_FAMILY_TRIFLEX`), checksum, accessors for the encoder and the OK reply. |
| `jiga_pop.h/.c` | yes | Table driven stepper of the Pop tests. A test is a `jiga_pop_def_t` (cycle rows, final rows, cycle count, CMD2 of the safe stop). `jiga_pop_def_for(test)` returns it. |
| `jiga_triflex.h/.c` | yes | Table driven stepper of the Triflex tests: ready phase, rows with position windows, encoder watchdog. A test is a `jiga_triflex_def_t`. `jiga_triflex_def_for(test)` returns it. |
| `jiga_models.h/.c` | yes | Tables 0, 1 and 2 (section 4), pop-up cleaning and matching, produto check, `jiga_models_select()`. |
| `jiga_link.h/.c` | no | FreeRTOS task that owns UART2 during a run, wraps the two steppers behind one runner interface, sends requests, sends the safe stop, hands the line back to the bridge. |
| `preset_server.c` (jig block of the `/iniciar` handler and `jiga_run_done()`) | no | Starts a run, refuses it when the selection does not allow one, turns the result into `/status`. |
| `selector_bridge.c`, `selector_tr_menu.c` | no | Provide the pop-up (`selector_tr_menu_popup()`) and the line handover (`selector_bridge_suspend_central()`). |
| `tests/test_jiga.c`, `tests/run_host_tests.ps1` | yes | Host tests (section 9). |

Dependencies: `jiga_link` uses `jiga_pop`, `jiga_triflex`, `jiga_wire`, `jiga_run`, `selector_bridge`.
`jiga_models` uses `jiga_run` and `jiga_wire`. The steppers know nothing about the UART or the clock:
the caller passes `now_ms` and the accepted responses in.

---

## 3. Data flow of a run

```
Stinger                 preset_server (httpd)            jiga_link task (prio 12)        Central / product
   | POST /iniciar            |                                   |                              |
   |  caminho = ""            |                                   |                              |
   |------------------------->| clear scratchpad, status 1        |                              |
   |                          | selector_tr_menu_popup()          |                              |
   |                          | jiga_models_select(popup,produto) |                              |
   |                          | jiga_link_supports(test)          |                              |
   |                          | jiga_link_start(test, done)       |                              |
   |<-------- 200 OK ---------| (or 500 + status 3 + message)     |                              |
   |                          |                                   | suspend_central(true, 200)   |
   |                          |                                   | runner_init / start          |
   |                          |                                   |-- request (lockstep) ------->|
   |                          |                                   |<-- response -----------------|
   | GET /status (poll)       |                                   |   stepper poll, next request |
   |------------------------->| status 1 (running)                |   ... (repeat 100 ms if idle)|
   |                          |                                   | PASS / FAIL                  |
   |                          |                                   |-- safe stop ---------------->|
   |                          |                                   | suspend_central(false, 200)  |
   |                          |<-- done(pass, reason) ------------| s_busy = false first         |
   |                          | status 2 or 3 (+ message)         |                              |
   |<-- GET /status ----------|                                   |  Prog mute, central returns  |
                                                                    to the selector dialect
```

1. The Stinger sends `POST /iniciar` with an empty `caminho`. The handler clears the scratchpad (no
   preset or macro), sets status 1 (running) and starts the jig path.
2. `selector_tr_menu_popup()` returns the central's start-screen text, two LCD rows joined by `/`.
   When there is none, the run is refused: `central not detected (no start screen)`. The handler
   replaces every `/` with a space.
3. `jiga_models_select(popup, produto, &sel)` cleans and matches the pop-up (table 1), reads the
   model row (table 0) and, when `JIGA_PRODUTO_CHECK_ENABLED` is 1, cross-checks the produto
   (table 2). Statuses: `JIGA_SEL_OK`, `JIGA_SEL_NOTE_UNLISTED` (run allowed, the note is added to
   the message list and the log), `JIGA_SEL_REFUSE_POPUP_UNKNOWN`, `JIGA_SEL_REFUSE_MISMATCH`,
   `JIGA_SEL_REFUSE_NO_TEST` (a stub or `JIGA_TEST_NONE` model).
4. `jiga_link_supports(sel.test)` must be true (a stepper exists), else the run is refused with
   `no jig test for this model`.
5. `jiga_link_start(sel.test, jiga_run_done)` wakes the link task. It returns false when a run is
   going, the test is unsupported or the task cannot be created: refused as `jig link unavailable`.
6. A refusal sets status 3, adds the message and answers `/iniciar` with HTTP 500. Nothing was sent
   to the central. Otherwise `/iniciar` answers 200 and the Stinger polls `/status`.
7. The link task calls `selector_bridge_suspend_central(true, 200)`. The bridge's panel port stops
   using UART2. On failure see section 7.
8. `run_test()` builds the runner (`runner_init`), flushes the UART input and loops: read bytes, feed
   the parser, give each accepted response to the stepper, call the stepper's `poll`. While the state
   is `JIGA_RUN_RUNNING` it sends `out.req` (lockstep, see section 7).
9. On PASS, FAIL or timeout the loop ends and `send_stop()` sends the stepper's safe-stop sequence.
10. The task resumes the bridge (`selector_bridge_suspend_central(false, 200)`), clears `s_busy`
    and then calls `jiga_run_done(pass, reason)`. Clearing `s_busy` first lets the Stinger post the
    next run as soon as it sees the result.
11. `jiga_run_done()` sets status 2 on a pass, or status 3 with `jig test failed: <reason>` on a
    failure. A note already in the message list stays.

After the run the Prog is mute. The bridge resumes with its reply gate closed (the menu), so it does
not answer the central either, and the central falls back to the selector dialect by its own timeout
(J1, J7).

---

## 4. Tables (`main/jiga_models.c`)

### 4.1 Table 0: model to family and test

`s_models[]`, one row per model: `{ model, name, family, test }`. The name is used in logs and
messages (`jiga_model_name()`).

| Model | Name | Family | Test |
|---|---|---|---|
| `JIGA_MODEL_LEGERO_V2` | `LEGERO_V2` | Pop | `JIGA_TEST_LEGERO` |
| `JIGA_MODEL_CANCELA_V1` | `CANCELA_V1` | Pop | `JIGA_TEST_STUB` |
| `JIGA_MODEL_AGILITY_SP` | `AGILITY_SP` | Pop | `JIGA_TEST_SP` |
| `JIGA_MODEL_AGILITY_HIBRIDA` | `AGILITY_HIBRIDA` | Pop | `JIGA_TEST_HIBRIDA_AXIS` |
| `JIGA_MODEL_AGILITY_AXIS` | `AGILITY_AXIS` | Pop | `JIGA_TEST_HIBRIDA_AXIS` |
| `JIGA_MODEL_FULL_RANGE` | `FULL_RANGE` | Triflex | `JIGA_TEST_FULL_RANGE` |
| `JIGA_MODEL_CONNECT` | `CONNECT` | Triflex | `JIGA_TEST_CONNECT` |
| `JIGA_MODEL_FACILITY` | `FACILITY` | Triflex | `JIGA_TEST_FACILITY` |
| `JIGA_MODEL_FACILITY_AXIS` | `FACILITY_AXIS` | Triflex | `JIGA_TEST_FACILITY` |

`JIGA_TEST_STUB` is a recognised model with no test: the run is refused with
`model CANCELA_V1: jig test not implemented yet (stub)`. `JIGA_TEST_NONE` is the same case with the
message `model <name> has no jig test implemented`.

### 4.2 Table 1: pop-up key to model

`s_popups[]`, one row per pop-up text: `{ key, model }`. Keys are UPPER CASE with single spaces.

Cleaning (`clean_popup`): keep letters, digits, `.`, `-`, `_` and single spaces; drop other
characters; drop the text before the first anchor found, tried in the order `TRIFLEX`, `AGILITY`,
`FACILITY`; case is kept and compared case-insensitively.

Matching (`match_cleaned`):

1. A row matches when its key is a prefix of the cleaned text that ends at the end of the text or
   before a space (`key_matches`). So `AGILITY SP V1.1` matches `AGILITY SP V1.1` and
   `AGILITY SP V1.1 X`, not `AGILITY SP V1.10`. The first matching row wins, which is why
   `TRIFLEX FACILITY AXIS` is listed before `TRIFLEX FACILITY`.
2. When no key matches and the cleaned text has at least `POPUP_PARTIAL_MIN` (8) characters, a banner
   cut short is accepted when the text is a prefix of one or more keys and all of them map to the
   same model. Keys of two models give `JIGA_MODEL_UNKNOWN`.
3. Otherwise `JIGA_MODEL_UNKNOWN`: the run is refused with
   `central pop-up "<text>" not recognised`.

Keys today:

| Model | Keys |
|---|---|
| Legero V2 | `AGILITY LEGERO V2.3`, `V2.4`, `V2.5`, `V2.6` |
| Cancela V1 | `AGILITY CANCELA V1.3`, `V1.4`, `V1.5`, `V1.6` |
| Agility SP | `AGILITY SP V1.0`, `V1.1`, `V1.2`, `V1.3` |
| Agility Hibrida | `AGILITY HIBRIDA V1.4`, `V1.5`, `V1.6`, `V1.7` |
| Agility Axis | `AGILITY AXIS V1.0`, `V1.1`, `V1.2` (V1.2 assumed, J9) |
| Full Range | `TRIFLEX FULL RANGE` |
| Connect | `TRIFLEX CONNECT` |
| Facility Axis | `TRIFLEX FACILITY AXIS` (text unconfirmed, J13) |
| Facility | `TRIFLEX FACILITY` |

### 4.3 Table 2: produto code to model

`s_produtos[]`, one row per produto: `{ produto, model }`. Used only by the produto check. Rows today
are placeholders, not real products: `12345` and `12346` (Legero V2), `12347` (Hibrida) and `12348`
(Facility Axis); the last two exist for the host tests.

`JIGA_PRODUTO_CHECK_ENABLED` (default 0, set it on the compiler line or in `jiga_models.h`):

| Value | Behaviour |
|---|---|
| 0 | The produto is ignored. The pop-up alone decides. |
| 1 | The produto is trimmed. A blank produto is ignored. A produto not in table 2 adds a note (`JIGA_SEL_NOTE_UNLISTED`, `produto <code> not in table, test chosen by pop-up only`) and the run goes on. A listed produto whose model runs another test than the pop-up model is refused (`JIGA_SEL_REFUSE_MISMATCH`). |

The comparison is by test, not by model (`same_test`): two models of one family that share a test do
not refuse each other. Facility and Facility Axis, and Hibrida and Axis, are such pairs. The pop-up
always decides the model that runs.

`jiga_models_select_ex()` takes the flag as a parameter, so the host tests exercise both behaviours.

### 4.4 Recipes

Always finish a recipe with `.\tests\run_host_tests.ps1` (section 9) and, for a change in `main\`,
`.\scripts\build.ps1` until it ends with `Project build complete.`

**Add a produto code**

1. Open `s_produtos[]` in `main/jiga_models.c`.
2. Add one line `{ "<code>", JIGA_MODEL_<X> },`, aligned with the others. The model must already
   exist in table 0. Codes are compared exactly after trimming spaces.
3. Replace or remove the `PLACEHOLDER` rows when the real list is known. Keep `12347` and `12348`
   or update the tests that use them (`test_models` in `tests/test_jiga.c`).
4. Add a case to `test_models` for the new code, with the check flag 1 (a match, and a mismatch).
5. The check only acts with `JIGA_PRODUTO_CHECK_ENABLED=1`.

**Add a pop-up version** (an existing model, a new version text)

1. Add a line to `s_popups[]`: `{ "AGILITY <NAME> V<x.y>", JIGA_MODEL_<X> },`, upper case, single
   spaces, next to the other versions of the model.
2. Put a longer key before a shorter one it extends (the first match wins).
3. Add cases to `test_models`: the exact text, a lower-case or noisy variant, and a neighbouring
   version that must stay refused.
4. Update the version list in the study note of the family and in `docs/jiga-protocol.md` section 8.

**Add a model** (a new product that runs an existing test)

1. Add the enum value in `jiga_model_t` (`main/jiga_models.h`). Keep `JIGA_MODEL_UNKNOWN = 0`.
2. Add one row to `s_models[]` with name, family and an existing test.
3. Add its pop-up keys to `s_popups[]` (recipe above).
4. Optionally add produto rows to `s_produtos[]`. When the model shares a test with another one,
   the produto check already treats them as compatible.
5. Add cases to `test_models`: pop-up match, name, family and test.

**Add a Pop test** (a new table for the Pop framer)

1. Add a `JIGA_TEST_<X>` value in `jiga_test_t` (`main/jiga_run.h`) with a comment.
2. In `main/jiga_pop.c` define the cycle rows and the final rows (`jiga_step_t`: `cmd1`, `cmd2`,
   `hold_u`, `check`), a `jiga_pop_def_t` (name, tables, cycle count, `stop_cmd2`) and a `case` in
   `jiga_pop_def_for()`. Checks available: `JIGA_CHK_ENC_B`, `JIGA_CHK_ENC_A`, `JIGA_CHK_ENC_CMP`,
   `JIGA_CHK_OK`, `JIGA_CHK_NONE`. Reuse the command macros (`CMD_MOTOR_ON` and the rest).
3. Point the model row of table 0 at the new test (or add a model).
4. `jiga_link` needs no change: `jiga_link_supports()` and `runner_init()` ask `jiga_pop_def_for()`.
5. The total run limit is computed from the tables (section 7), so no number to set.
6. Add a host test next to `test_legero` (pass, a stuck encoder if the test has a check, a missing
   response, the safe stop). Document the test in `docs/jiga-protocol.md` section 8 and the open
   questions.

**Add a Triflex test**

1. Add a `JIGA_TEST_<X>` value in `jiga_test_t`.
2. In `main/jiga_triflex.c` reuse `s_set10` or `s_set20`, or add a table of `jiga_tf_step_t` rows
   (`cmd`, `moving`, `guard`). Add a `jiga_triflex_def_t` with the request id (`'C'` or
   `'L'`: `jiga_wire_build_triflex_request()` refuses any other), a name, the table, its row count
   and the cycle count.
3. Add one row to `s_tests[]` with `enabled = true`. A row with `enabled = false` keeps the table
   but `jiga_triflex_def_for()` returns NULL, so the test cannot be selected.
4. A new window means a new `jiga_guard_t` value before `JIGA_GUARD_COUNT`, a line in `s_windows[]`
   and a case in `guard_ok()`.
5. Point the model row of table 0 at the test. `jiga_link` needs no change.
6. Add a host test next to `test_triflex_connect` with the simulated product (`tf_sim_t`).

**Add a new family** (a new framer)

1. `main/jiga_wire.h`: add a `jiga_family_t` value and the header constants. `main/jiga_wire.c`: add a
   request builder, a branch in `jiga_wire_parser_feed()` for the new family, and its accessors.
   Keep the rule that a response is accepted only with its checksum and stop byte when the protocol has
   them.
2. New module `main/jiga_<family>.c/.h`, pure C, with the same interface as the steppers:
   `*_def_for(test)`, `*_init`, `*_start`, `*_on_response`, `*_poll`, `*_abort`. Fill a `jiga_out_t`
   with the request, the safe-stop sequence (at most 2 requests, `out->stop[2]`) and the failure
   reason. Add the fields the request needs to `jiga_request_t` if the existing four do not fit.
3. `main/jiga_link.c`: add the family to `send_request()`, to the `runner_t` union and to
   `runner_init()`, `runner_start()`, `runner_on_response()` and `runner_poll()`; add the stepper to
   `jiga_link_supports()`.
4. Add the `.c` to `SRCS` in `main/CMakeLists.txt` and to `$srcs` in `tests/run_host_tests.ps1`.
5. Add tests for the framer and the stepper, then tables 0 and 1 for the models.
6. Update this document, `docs/jiga-protocol.md` and `.kiro/steering/structure.md`.

---

## 5. Supported matrix

Request layouts: Pop `7E 08 'J' CMD1 CMD2 CMD3 <cks> 81` (CMD3 always 0), Triflex
`7E 08 <id> 'T' <CmdJiga> 20 <cks> 51`. The checksum is the bitwise NOT of the XOR of the bytes before it.
Every test runs 3 cycles.

| Model | Pop-up keys | Family | Test | Request id | Polarity set | CMD2 | Status |
|---|---|---|---|---|---|---|---|
| Agility Legero V2 | `AGILITY LEGERO V2.3` to `V2.6` | Pop | `JIGA_TEST_LEGERO` | `'J'` | n/a | 1 | runs |
| Agility Hibrida | `AGILITY HIBRIDA V1.4` to `V1.7` | Pop | `JIGA_TEST_HIBRIDA_AXIS` | `'J'` | n/a | 0 | runs |
| Agility Axis | `AGILITY AXIS V1.0` to `V1.2` | Pop | `JIGA_TEST_HIBRIDA_AXIS` | `'J'` | n/a | 0 | runs |
| Agility SP | `AGILITY SP V1.0` to `V1.3` | Pop | `JIGA_TEST_SP` | `'J'` | n/a | 0 | runs |
| Agility Cancela V1 | `AGILITY CANCELA V1.3` to `V1.6` | Pop | `JIGA_TEST_STUB` | none | n/a | n/a | stub, run refused (J8) |
| Triflex Full Range | `TRIFLEX FULL RANGE` | Triflex | `JIGA_TEST_FULL_RANGE` | `'C'` | set 10 | n/a | runs |
| Triflex Connect | `TRIFLEX CONNECT` | Triflex | `JIGA_TEST_CONNECT` | `'C'` | set 20 | n/a | runs |
| Triflex Facility | `TRIFLEX FACILITY` | Triflex | `JIGA_TEST_FACILITY` | `'L'` | set 20 | n/a | runs |
| Triflex Facility Axis | `TRIFLEX FACILITY AXIS` | Triflex | `JIGA_TEST_FACILITY` | `'L'` | set 20 | n/a | runs |

"Runs" means implemented and host tested, not bench validated (section 8).

Pop rows (CMD1 values: 0 motor opposite, 1 motor on, 2 motor off, 6 config, 7 end of stroke, 11
rest). Holds are in U (`JIGA_MS_PER_U` ms each):

| Test | Cycle (12 rows, 4150 U) | Final (2 rows, 150 U) | Checks |
|---|---|---|---|
| Legero, Hibrida / Axis | CMD1 6 (100, store encoder B), 11 (0), 1 (1000, store A), 1 (1000, A must differ from B), 2 (10), 2 (10), 11 (10), 0 (1000), 0 (1000), 11 (10), 2 (10), 11 (0) | 7 (50), 6 (100, reply must be `OK`) | encoder stuck, final OK |
| SP | 11 (100), 1 (1000) x2, 2 (1000) x2, 11 (1000), 0 (1000) x2, 2 (1000) x2, 11 (1000): 11 rows, 10100 U | 7 (50), 6 (100, reply must be `OK`) | final OK only |

A Pop step ends when its hold has elapsed and at least one response arrived after the step began.

Triflex rows (CmdJiga, 7 rows of 254 U each; bits: FWR 0x04, REV 0x08, HIGHsp 0x10):

| Set | Rows (CmdJiga) | Guards (rows 1 to 7) |
|---|---|---|
| 10 (Full Range) | 0x04, 0x14, 0x00, 0x08, 0x18, 0x08, 0x00 | START, STOP, none, RETURN, END, none, none |
| 20 (Connect, Facility, Facility Axis) | 0x04, 0x0C, 0x00, 0x10, 0x18, 0x00, 0x00 | START, STOP, none, RETURN, END, none, none |

Rows 1, 2, 4, 5 and 6 are marked as commanding the motor in set 10 (watchdog active); in set 20 rows
1, 2, 4 and 5 are. Position windows (strict bounds, 16 bit encoder, side A counts up from about 0,
side B down from 65535):

| Guard | Side A | Side B | Rule |
|---|---|---|---|
| START | 50 to 150 | 65450 to 65500 | either side; marks the side seen |
| STOP | 700 to 900 | 64650 to 64800 | needs the side marked by START |
| RETURN | 500 to 600 | 64900 to 65000 | needs the side marked by START |
| END | 10 to 100 | 65400 to 65550 | either side |

---

## 6. Wire parser notes

- Pop responses start `7E 0D 'J'` (declared size `JIGA_POP_RESP_SIZE`) and are accepted at the 12th
  byte with no checksum (`JIGA_POP_RESP_ACCEPT_LEN`). The encoder is byte 9, the `OK` reply is bytes 4
  and 5.
- Triflex responses are 17 bytes (`JIGA_TRIFLEX_RESP_LEN`) or 19 bytes (`JIGA_TRIFLEX_RESP_LEN_IA`, Axis),
  accepted only with a valid checksum and stop byte `0x51`. The encoder is `raw[5] << 8 | raw[6]`.
- The Triflex response id may be `'C'`, `'L'`, `'P'` or 0x00 whatever the test (J12, J13).
- The parser skips garbage and resyncs on the next `0x7E`. Triflex keeps the bytes of a failed
  frame in a replay queue (`pend`), so a frame that completes inside the replay of another one is not
  lost. Leftover queued bytes are processed on the next received byte.

---

## 7. Safety and timeouts

| Item | Value | Where |
|---|---|---|
| Safe stop | On every exit (PASS, FAIL, timeout, abort), by the stepper's `out.stop[]` | `send_stop()` in `jiga_link.c` |
| Pop safe stop | CMD1 2 then CMD1 11, both with the test's `stop_cmd2` | `jiga_pop.c` `fill_out()` |
| Triflex safe stop | One request with CmdJiga 0 | `jiga_triflex.c` `fill_out()` |
| Stop confirmation | Before each stop request: `uart_flush_input()` and `jiga_wire_parser_reset()`. The request is repeated every `RETX_MS` until a response parsed after that write arrives, or `STOP_WAIT_MS` passes. A missing response only logs a warning. | `jiga_link.c` |
| Response timeout | `JIGA_POP_RESP_TIMEOUT_MS` and `JIGA_TRIFLEX_RESP_TIMEOUT_MS`, 1000 ms since the last response (or the start) | steppers |
| Request repeat (`RETX_MS`) | 100 ms, a guess (J1) | `jiga_link.c` |
| Stop wait (`STOP_WAIT_MS`) | 500 ms per stop request | `jiga_link.c` |
| Handover wait (`SUSPEND_WAIT_MS`) | 200 ms, each way | `jiga_link.c` |
| Triflex ready phase | CmdJiga 0 until `JIGA_TRIFLEX_READY_MS` (2000 ms) after the first response | `jiga_triflex.h` |
| Triflex hold | `JIGA_TRIFLEX_HOLD_U` (254 U) per row | `jiga_triflex.h` |
| Window timeout | `JIGA_TRIFLEX_WINDOW_TIMEOUT_MS`, 10000 ms past the hold, placeholder (J11) | `jiga_triflex.h` |
| Encoder stall watchdog | `JIGA_TRIFLEX_ENC_STALL_MS`, 5000 ms without an encoder change on a row that commands the motor | `jiga_triflex.h` |
| `JIGA_MS_PER_U` | 5 ms, from a rough observation (Legero run of about 1 min on the original jig), to calibrate on the bench (J6) | `jiga_run.h` |
| `JIGA_TOTAL_MARGIN_MS` | 10000 ms added to every total limit | `jiga_run.h` |
| Link task | name `jiga_link`, priority 12 (`LINK_TASK_PRIO`), stack 4096 bytes (`LINK_TASK_STACK`), created on the first run and kept | `jiga_link.c` |

Total run limit (computed in each stepper's `init`, can be overridden after init). With
`JIGA_MS_PER_U` = 5:

- Pop: `(sum(cycle hold_u) * cycles + sum(final hold_u)) * JIGA_MS_PER_U + JIGA_TOTAL_MARGIN_MS`.
  Legero and Hibrida / Axis: (4150 * 3 + 150) = 12600 U, 73000 ms. SP: (10100 * 3 + 150) = 30450 U,
  162250 ms.
- Triflex: `rows * JIGA_TRIFLEX_HOLD_U * cycles * JIGA_MS_PER_U + JIGA_TRIFLEX_READY_MS + cycles *
  guard_rows * JIGA_TRIFLEX_WINDOW_TIMEOUT_MS + JIGA_TOTAL_MARGIN_MS`. Every Triflex test has 7 rows,
  4 guard rows and 3 cycles: 26670 + 2000 + 120000 + 10000 = 158670 ms.

Failure texts (`jiga_fail_str()`): `encoder did not change with the motor on` (Pop stuck check),
`no response from the product`, `config command not answered with OK`,
`total run time limit exceeded`, `aborted`, `motor commanded but the encoder did not change for 5 s`,
`encoder did not reach the expected position window in time`. The `/status` message is
`jig test failed: <text>`.

Lockstep: the first request goes out at once. Afterwards a request goes out for every accepted
response, carrying the stepper's current command, and the last request is repeated every 100 ms when
no response comes. The link never calls the steppers' `abort` (no HTTP path cancels a run); `JIGA_FAIL_ABORTED` is
reachable only from the host tests.

If the bridge does not release the line (`selector_bridge_suspend_central(true, 200)` fails), the
test does not start: no request of any kind is sent, the reason is `selector link unavailable`
and the result is a FAIL (status 3). The task still calls the resume. If the resume is not confirmed
the task logs `The selector bridge did not confirm the resume` and goes on: the result is still reported
and `s_busy` is cleared.

A run that fails in the middle of a motor row still sends the stop: the stop sequence does not depend
on the reason. If the product does not answer the stop either, the Prog logs a warning and goes mute;
whether the product then stops by itself is open (J2).

---

## 8. Deviations from the original jig

Differences between this port and the original XMC1100 firmware (details in the open questions):

1. Model selection: the original detects the family from the banner or by probing. The Prog uses the
   central's start-screen pop-up. The produto is only a cross-check (default off).
2. Connect runs set 20, the banner path of the original. The original's probe path uses set 10
   (J12).
3. Hibrida, Axis and SP send CMD2 = 0 in every request and in the safe stop. The original inherits
   CMD2 from the previous test (J9, J10).
4. Axis V1.2 is assumed to exist; the original table lists V1.1 twice and omits V1.2 (J9).
5. Triflex side marks are cleared at the start of every cycle. The original never clears them (J11).
6. Triflex window timeout of 10000 ms past the hold. The original waits forever (J11).
7. Triflex encoder watchdog (5 s) on every row that commands the motor, and in set 20 the HIGHsp row
   counts as motor. The original watchdog does not count it (J11, J12).
8. Triflex ready phase of 2000 ms with CmdJiga 0 after the first response (J11).
9. The Triflex parser accepts the response id `'P'` for every test. The original accepts `'L'`, `'C'`
   and 0x00 (J13).
10. Added response timeout (1000 ms) and total run limit, in every family. Agility SP has no encoder
    check and no fail path in the original; the Prog only adds the timeouts and the final `OK` check.
11. Safe stop on every exit with a confirmation wait. Pop: CMD1 2 then 11. Triflex: CmdJiga 0.
12. Cancela is a stub: recognised, refused, no command sent (J8).
13. The Prog is mute after a run. The original keeps its own timing and display (J1, J7).
14. All waits use `JIGA_MS_PER_U` milliseconds per unit; the original counts main-loop turns (J6).

---

## 9. Not verified on hardware

| Item | Open question |
|---|---|
| Central timeout back to master mode, what restarts it; 100 ms repeat is a guess | J1 |
| Whether a motor command stays active after the central's timeout | J2 (the safe stop makes it moot) |
| Whether the central takes jig requests while it repeats its start screen | J3 |
| Handover from the bridge to the jig and back; bytes during the mode switch | J5 |
| Time between runs; menu state after a run | J7 |
| Calibration of `JIGA_MS_PER_U` and the total limits | J6 |
| Cancela test | J8 |
| Hibrida and Axis: V1.2 exists, CMD2 | J9 |
| SP: encoder exists, CMD2, a dead motor can pass | J10 |
| Full Range: windows, side marks, timeouts, watchdog | J11 |
| Connect: set 20, the 0x0C row, response id | J12 |
| Facility and Facility Axis: response id and length, pop-up text, the 0x0C row | J13 |

J4 (which UART reaches the product) is resolved: UART2, GPIO17 TX / GPIO16 RX. The first bench
session should capture a run with the Saleae (J1, J3, J5, J6), then run each family and log the
encoder per row (J11 to J13). The open questions give a budget: after 3 failed attempts on a healthy
unit, stop and report before changing a table, window or id check.

Known low-risk gaps from the code review: a late reply to a retransmitted stop request can confirm the
next stop request, and leftover replay bytes in the Triflex parser wait for the next received byte.

---

## 10. Host tests

`tests/test_jiga.c` is a single C file with its own check macro. It covers the wire framer (Pop and
Triflex, resync, replay, bad checksum), the Pop steppers (Legero, Hibrida / Axis, SP: pass, stuck
encoder, missing response, timeouts, safe stop), the Triflex steppers (Full Range, Connect, Facility
with a simulated product: passes and failures, abort, side marks) and the model tables
(pop-up matching, cut banners, word boundary, produto check). `jiga_link.c` is not covered because it
needs the ESP-IDF driver.

Run:

```powershell
.\tests\run_host_tests.ps1
```

The script compiles the test twice with `-std=c11 -Wall -Wextra -Werror`, once with
`JIGA_PRODUTO_CHECK_ENABLED=0` and once with `1`, and runs both. Output ends with
`452 checks, 0 failed` for each; the exit code is 1 on any failure. The executables go to
`build\host_tests`. It needs a host C compiler: the script uses `zig cc` from the `ziglang` pip
package installed in `C:\Espressif\host_test_zig` (the header of the script has the install command;
`JIGA_TEST_PY` and `JIGA_TEST_ZIG_DIR` override the paths). The host tests are not part of the firmware
build.
