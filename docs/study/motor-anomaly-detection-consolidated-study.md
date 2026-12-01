# Motor anomaly detection on the Prog jig: consolidated feasibility and implementation study

Read-only study. No code, doc, steering, config or build file was changed and nothing was built. This is the only file written; it sits under `.agents/`, which `.gitignore` excludes [V `.gitignore` line 3]. Repo snapshot: `HEAD 8cde41c`, clean working tree at the start. Web sources accessed 2026-11-30.

Inputs: **R1** `.agents/tasks/motor-encoder-accelerometer-study.md` (first study), **R2** `.agents/tasks/ppa-motor-families-addendum.md` (web research, seed fault list), **R3** `.agents/tasks/ppa-motor-families.md` (PPA family reference). The analysis was redone from the repo and the web. Earlier claims that were reused are labelled.

**Scope correction applied throughout.** The second encoder and the accelerometer are temporary jig fixtures. The encoder couples to a shaft only during the test and is removed afterwards. The accelerometer is attached with a quick-release fixture on each unit. Both belong to the jig, not to the product or its central, and their electronics are a jig-side peripheral of the Prog.

| Label | Meaning |
|---|---|
| [V] | Verified in this pass in the repo or the local ESP-IDF v5.4.4 tree (path, symbol, line or section) |
| [E Sn] | Verified in this pass on the public web; `Sn` resolves to a URL in Appendix A |
| [P Rn] | Taken from earlier report Rn, not re-checked in this pass |
| [I] | Inferred; reasoning or arithmetic shown, or standard engineering practice |
| [H] | Needs a bench, line, schematic or datasheet check |
| [Q] | Open point for the user or PPA engineering (list in section 8.4); not assumed |

---

## 0. Executive summary

### 0.1 Answer

The idea is viable for faults that change motion, vibration, sound or current, which covers most of what the operator judges today by eye, ear and hand. A sensor-based check can beat the operator on repeatability (same limit every unit and shift), on small deviations a person cannot quantify (ramp time, slip, coast-down, 2x-line hum) and on keeping a numeric record per unit. It cannot see faults with no mechanical or electrical symptom during a 30 to 150 s run (thermal, insulation, cosmetic). "Outperforms the operator" must be proven with labelled units and seeded faults (sections 5 and 6); it is a result to measure, not a design input.

**Recommendation: DO a jig-side measurement campaign in shadow mode now. DEFER any change to the PASS/FAIL verdict, any Prog PCB change and the S3. DROP nothing yet, but de-prioritize the motor-shaft encoder wherever the shaft end is not exposed at the test stage.**

Key findings:

1. Motor types are now mostly confirmed on PPA's own pages: Agility Legero, Híbrida and SP drive single-phase AC induction motors; Triflex Full Range, Facility and Connect are inverters for induction (AC) motors [E S1, S2, S4, S5, S6, S8, S9]. Axis and Facility Axis are unknown, and no jig family maps clearly to BLDC (section 1.3).
2. The DUT encoder is a disc with two sensors inside the gearbox [E S15, S16]. The Prog reads it only through the 9,600-baud lockstep link, about 25 to 40 samples/s, with up to one 10 ms tick of timestamp delay [V `main/jiga_link.c` `read_responses()`]. A jig encoder adds a kHz-rate speed and angle reference. On SP operators with an analog limit (no encoder, for example DZ Stark SP [E S13]) it is the only motion proof besides mains current; today an SP run passes with a dead motor if the central answers [V `main/jiga_pop.c` `s_sp_cycle`, all checks `JIGA_CHK_NONE` except the final OK].
3. With the encoder as a temporary fixture, the hard part is the coupling, not the sensor. The output pinion of sliding (DZ) operators is exposed by design, so a fixture rack or gear with an encoder can engage it on every unit; paired with the DUT encoder it measures backlash and, under a load, clutch slip. A contactless magnetic encoder on the motor's non-drive end works only if the fan end is reachable at the test stage [Q]. A friction wheel slips and is a poor reference (section 2.4).
4. The accelerometer has the noise margin (75 µg/√Hz [E S18] against about 13 to 26 mg expected at 1x shaft speed, more than 40 dB [I]), but the per-unit quick-release mount is the dominant error source: softer mounts cut the usable band to about 1 to 3.5 kHz [E S22]. The design integrates the sensor into the clamp or locating fixture with a controlled force and checks the mount on every run (gravity vector, tap response, motor-off ambient) (section 2.3).
5. A microphone is added as a Phase 1 candidate: no contact and no per-unit mounting step. The closest published end-of-line study on geared motors chose acoustics over vibration for test-time and variant reasons and found industrial noise (hammer blows, compressed air) the main problem [E S23].
6. Mains current and voltage at the jig outlet is the cheapest strong channel for the single-phase families: capacitor, winding, drag and wrong-variant faults change current, power factor or the start transient [I]. A clamp CT and an isolating transformer keep the electronics off the mains. On inverter families, mains-side current measures load only; motor phase current needs Hall clamps (section 2.6).

7. The response bytes the Prog ignores are already stored in `jiga_response_t.raw` for every accepted frame [V `main/jiga_wire.c` `jiga_wire_parser_feed()`]. Logging them is a small pure-C change. They can also be captured today with no firmware change by sniffing UART2 with the Saleae setup the project already uses [V `docs/protocol-analizer/`].
8. The current module (ESP32-WROOM-32D) is sufficient as the jig controller. Flash is ample: `build/prog_wifi.bin` is 991,648 B of a 1,966,080 B OTA slot, 50.4 % [V]. CPU is ample: the full feature pipeline costs about 12 % of one core at 160 MHz (section 3.8). RAM is tight for an in-Prog pipeline (about 60 KB trimmed, 140 KB full), and pins are insufficient for the full sensor set: about 7 clean spare GPIOs with unknown PCB routing, and GPIO21 probably drives the ENC28J60 reset [V schematic text; H].
9. Chosen architecture: a jig-side sensor front end (FE) with its own MCU, synchronized to the jig phases, reporting features and a result. The ESP32-S3-WROOM-1 N16R8 fits that FE well (8 MB PSRAM, SIMD, 4 PCNT units, 2 I2S). The Prog changes are small: phase events, the DUT frame trace, and later relaying the FE result into `/status`.
10. Porting the Prog itself to the S3 is feasible but not a drop-in: 7 of the 14 GPIO functions used today move, the Ethernet bus init `spi_bus_initialize(..., 1)` is rejected on the S3 so `ESP_ERROR_CHECK` would abort at boot with Ethernet enabled [V `main/ethernet_manager.c`, IDF `esp_driver_spi/src/gpspi/spi_common.c`], and a new `HW_VERSION` and 16 MB partition table are needed. Estimate: 8 to 13 engineer-days of firmware plus a PCB respin. No phase of this plan needs it (section 4).
11. Corrections to the earlier reports: the ENC28J60 runs on `SPI3_HOST` (host id 2), not SPI2, so a sensor bus would use SPI2 [V IDF `hal/include/hal/spi_types.h`]; GPIO21 is probably not free; Phase 0 cannot rely on `ESP_LOGI` because the runtime log level is WARN [V `sdkconfig.defaults`]; `GET /info` already reports heap and CPU load, so the heap check needs no code [V `main/preset_server.c` `/info` handler]; the Prog has no wall-clock time today (no SNTP call in `main/`) [V grep].

### 0.2 Recommendation per family

| Jig family | Motor (confidence) | Verdict | First sensors | Main reason |
|---|---|---|---|---|
| Agility Legero V2.3-V2.6 | Single-phase AC, 2-pole, 3,480 rpm (high) | **DO, pilot** | Clamp-integrated accelerometer, microphone, mains I/V, DUT bytes; jig encoder on the output (DZ) or motor end if exposed | Longest steady windows (2 x 10 s motor-on per cycle), a forward-to-reverse change with about 150 ms off, highest speed |
| Agility SP V1.0-V1.3 | Single-phase AC (high); some operators have no encoder (high) | **DO, second** | Mains I/V (proves the motor ran), accelerometer or microphone, jig encoder where a shaft is exposed | No movement check today; 10 s motor-off rows give a full coast-down |
| Agility Híbrida V1.4-V1.7 | Single-phase AC (high); 1,740 rpm class (medium) | **DO, third** | As Legero, separate baseline | Same rows as Legero with CMD2 = 0; different motor speed and capacitor |
| Agility Axis V1.0-V1.2 | Unknown (low) | **DEFER** | n/a | Motor type and V1.2 existence open (J9) |
| Triflex Full Range | Three-phase induction on inverter (high) | **DEFER** to Phase 1b | Speed reference (DUT A/B tap or jig encoder), accelerometer with order normalization, motor phase current (Hall clamps) | 1.27 s rows, variable speed, strongest EMI, windows not bench-validated (J11) |
| Triflex Facility | Three-phase induction on inverter (high) | **DEFER** until J13 | As Full Range | Same rig as Full Range |
| Triflex Connect | Inverter for AC motors (medium); 24 V and brushless variants exist | **DEFER** until J12 and the variant mapping | As Full Range; BLDC variant: Hall tap and DC shunt | Set 20 commands unconfirmed |
| Triflex Facility Axis | Unknown (low) | **DEFER** | n/a | Pop-up text and response id unconfirmed (J13) |
| Agility Cancela | n/a | **Out of scope** | n/a | Stub, no jig test (J8) |

### 0.3 Recommendation per sensor

| Sensor or signal | Verdict | Phase | Condition to proceed |
|---|---|---|---|
| DUT jig-link bytes now ignored | **DO** | 0 | None for logging; meaning from PPA [Q] |
| Mains current and voltage (single-phase families) | **DO** | 1 | Clamp CT and isolating transformer; electrical safety review |
| Accelerometer, IIS3DWB class, clamp-integrated quick-release mount | **DO, shadow** | 1 | Gauge R&R with re-mounting below 30 % %GRR on the key features |
| Microphone, MEMS, fixed position, partial hood | **DO, shadow, compared with the accelerometer** | 1 | Ambient-noise gate works |
| Jig encoder on the output (DZ pinion and fixture rack or gear) | **DO where the operator type allows** | 1 | Zero-backlash coupling, guarding |
| Jig encoder on the motor non-drive end (contactless magnetic) | **DEFER** | 1b | Shaft end reachable at the test stage [Q] |
| DUT A/B tap through a T-adapter cable | **DEFER** | 1b | Levels and pinout from PPA [Q] |
| Motor phase current, Hall clamps (inverter families) | **DEFER** | 1b or 2 | Cost and EMI tests |
| Temperature and humidity (covariates) | **DO** | 1 | None |
| Friction-wheel encoder as the reference | **DROP** | n/a | Slip makes it a poor reference |
| On-device ML on the Prog | **DEFER** | 3 or later | After the offline proof |

### 0.4 What changed versus the three earlier reports

| Topic | Earlier reports | This report | Basis |
|---|---|---|---|
| Where the sensors live | R1 put sensors on the Prog PCB | Both are temporary jig fixtures; electronics on a jig-side FE | User scope correction |
| Second encoder | R1: core idea; R2: drop as first choice (shaft inside the gearbox) | Conditional DO by operator type: output-side coupling on DZ pinions; motor-end magnetic only if exposed | Section 2.4 |
| Accelerometer | R1, R2: strong fit | Fit, but mount repeatability dominates; clamp-integrated mount plus per-run mount checks | [E S22], section 2.3 |
| Microphone | Not evaluated | Phase 1 candidate, non-contact | [E S23] |
| Mains current | R2 added it for single-phase | Kept; adds a 24-bit audio-class ADC front end and phase-current clamps for inverters | Section 2.6 |
| Sensor SPI bus | R1: ENC28J60 on SPI2, sensor on SPI3 | ENC28J60 is on `SPI3_HOST`; a sensor uses SPI2 through the GPIO matrix, avoiding strapping GPIO12 and GPIO15 | [V `hal/spi_types.h`: `SPI2_HOST=1`, `SPI3_HOST=2`; `main/ethernet_manager.c` host 2] |
| Spare GPIOs | R1: 13, 14, 21, 22, 27, 35, 36, 39 | GPIO21 probably carries net RST to the ENC28J60; GPIO25/26 (selector UART) show no net label in the V1.3 schematic text | [V `docs/sch/MA00476 - MODULO WIFI INFINITY S V1.3.pdf` text; H] |
| S3 port effort | R1: 3-6 d firmware + 3-5 d validation | 8-13 engineer-days including validation; adds the SPI DMA boot abort | Section 4 |
| Heap evidence | R1: unmeasured [H] | Still unmeasured, but `GET /info` exposes heap and CPU load, so Phase 0 needs no code | [V `main/preset_server.c`] |
| Bluetooth DRAM | R1: "might free tens of KB" | `.dram0.data` starts 56,160 B above 0x3FFB0000, consistent with the classic-ESP32 BT controller reservation; no BT API is called | [V ELF section addresses; grep]; [I] mapping |
| Legero speed | R2: fixed speed | PPA says Legero brings Jetflex technology to single-phase with precise ramps, so speed can vary within a row | [E S9] |
| FFT cost | R1: user reports | Official ESP-DSP cycle counts per chip | [E S30] |
| Data, ML, drift | R1: outline | Line data plan, record schema, ML pipeline, seasonal and fixture-wear updating | Sections 5 to 7 |

---

## 1. Consolidated problem statement and viability

### 1.1 What is under test

- The Prog plays the maintenance jig. It reads the model from the central's start-screen pop-up, drives the central over UART2 (9,600 8N1, 3.3 V) with the jig protocol and reports PASS (status 2) or FAIL (status 3 with a short reason) on `GET /status` [V `docs/jiga-architecture.md` sections 1, 3]. Nothing has run on a real product yet [V same file, status line].
- A jig family names a **central**, not an operator. One central family drives many operators: Legero technology appears on DZ Stark Legero (sliding), BV Potenza Legero and BV Levante Legero (tilt) [P R3 section 3]. The electrical sequence follows the central family; the mechanics the fixture must touch follow the **operator type** (sliding DZ, tilt BV, swing Pivo). So the fixture is keyed by operator type and the analysis by (central family, operator model) [I].
- Open [Q1, Q2]: what exactly the unit under test is (central alone on a jig motor, motor-gearbox on a jig central, or the complete operator), and at which assembly stage it runs (covers on or off). These decide shaft and mount access.
- Today the motor assembly is judged pass/fail by the operator's opinion of normal movement and vibration; no fault list exists (user statement).

### 1.2 What the jig measures today (re-verified in code)

| Item | Fact | Evidence |
|---|---|---|
| Pop rows (Legero; Híbrida/Axis with CMD2 = 0) | Per cycle: CONFIG 100 U, REST 0, MOTOR_ON 1000 + 1000 U, OFF 10 + 10 U, REST 10 U, OPPOSITE 1000 + 1000 U, REST 10, OFF 10, REST 0 = 4,150 U. Three cycles plus END_STROKE 50 and CONFIG 100 = 12,600 U | [V `main/jiga_pop.c` `s_legero_cycle`, `s_hibrida_axis_cycle`] |
| Real durations | `JIGA_MS_PER_U` = 5, uncalibrated (J6): 63 s per run, 73 s limit. Each direction runs 10 s. Only 30 U (about 150 ms) separate forward from reverse, so the motor is reversed while still turning | [V `main/jiga_run.h`]; [I] arithmetic |
| SP rows | REST 100, ON 2 x 1000, OFF 2 x 1000, REST 1000, OPPOSITE 2 x 1000, OFF 2 x 1000, REST 1000 = 10,100 U per cycle; 30,450 U = 152 s per run, limit 162 s | [V `main/jiga_pop.c` `s_sp_cycle`] |
| Pop encoder check | One byte `raw[9]`; A != B after the forward leg only; the reverse leg is never checked | [V `main/jiga_pop.c` `apply_check()`] |
| Triflex rows | 7 rows of 254 U (1.27 s), 3 cycles, 2 s ready phase. Set 10 (Full Range): FWR, FWR+HIGHSP, STOP, REV, REV+HIGHSP, REV, STOP. Set 20 (Connect, Facility): FWR, FWR+REV, STOP, HIGHSP, HIGHSP+REV, STOP, STOP (mirrored reading, J12) | [V `main/jiga_triflex.c` `s_set10`, `s_set20`] |
| Triflex encoder checks | 16-bit `raw[5] << 8 | raw[6]`; windows START 50-150, STOP 700-900, RETURN 500-600, END 10-100 on side A, mirrored near 65,535 on side B; 5 s stall watchdog on motor rows; 10 s window timeout (placeholder, J11) | [V `s_windows`, `run_row()`, `main/jiga_triflex.h`] |
| Triflex total limit | 26,670 ms of holds + 2,000 ms ready + 3 x 4 x 10,000 ms window timeouts + 10,000 ms margin = 158,670 ms | [V `total_limit_for()`]; [I] arithmetic |
| DUT encoder sample rate | Lockstep: one request per accepted response, repeated after 100 ms of silence (`RETX_MS`). Wire time per exchange 21 B (Pop) to 25-27 B (Triflex) at 960 B/s = 22 to 28 ms, plus the central's turnaround (unknown, J1/J3) and up to one 10 ms tick in `uart_read_bytes(..., 1)` | [V `main/jiga_link.c`; `sdkconfig` `CONFIG_FREERTOS_HZ=100`] |
| Timestamp quality | `now_ms()` from `esp_timer`, taken when the parser completes a frame; the central's sampling instant is unknown; jitter up to about 10 ms plus the UART RX idle timeout | [V `main/jiga_link.c`]; [I] |
| Failure texts | `jiga_fail_str()` into `char reason[48]`, then `/status` gets `jig test failed: <reason>` | [V `main/jiga_link.c` `link_task()`; `main/preset_server.c` `jiga_run_done()`] |
| Logging | `Step:` lines use `ESP_LOGI`; the runtime default level is WARN (`CONFIG_LOG_DEFAULT_LEVEL=2`), so they are hidden; `CONFIG_LOG_MAXIMUM_LEVEL=5` keeps them compiled in | [V `sdkconfig.defaults`, `sdkconfig`] |

The operator sees what the jig does not: speed and smoothness, noise character, vibration felt by hand, knocks at reversal, how the motor starts and stops. Today the jig proves only that the encoder count changed (Pop forward leg, Triflex windows) and that the central answered.

### 1.3 PPA families and motor types: merged and re-verified

| Claim | Status in this pass | Source |
|---|---|---|
| SP technology: single-phase AC induction motors, optimized reduction set | Re-verified | [E S1] |
| Jetflex: three-phase AC induction motor with frequency inverter | Re-verified | [E S2] |
| Jetflex Brushless: three-phase brushless DC motor with adaptive control | Re-verified | [E S3] |
| Agility Híbrida: central for single-phase induction motors; analog, hybrid or digital limit; PROG compatible | Re-verified | [E S4] |
| Triflex Facility: inverter for induction motors; digital or hybrid limit | Re-verified | [E S5] |
| Triflex Connect: inverter for AC motors; digital or hybrid limit; DIP switch, PROG, PROG-APP | Re-verified | [E S6] |
| Triflex Connect 24V: 24 V 130 W motor, battery operation, encoder plus magnetic reeds | Re-verified | [E S7] |
| Triflex Fullrange: inverter for induction motors; 127/220 VAC, 50 or 60 Hz; 15 V 400 mA accessory supply | Re-verified | [E S8] |
| BV Potenza Legero: single-phase, 3,480 rpm, 60 Hz output, 1:30, 35/15 µF, digital or hybrid limit, nylon wheel with metal core; Jetflex technology "now in a MONO version" with ramp precision | Re-verified | [E S9] |
| BV Levante Jetflex: three-phase, 5,800 rpm and 200 Hz max, 2:30, hybrid limit, nylon wheel | Re-verified | [E S10] |
| BV Levante Mono: single-phase, 1,740 rpm, 60 Hz, 1:26, 25/12 µF, analog limit | Re-verified | [E S11] |
| BV Portale Jetflex Brushless: "Brushless DC", 4,500 rpm max, 1:30; the page states both a mechanical micro-switch limit and a hybrid limit | Re-verified (page contradicts itself) | [E S12] |
| DZ Stark SP: SP technology with analog limit | Re-verified | [E S13] |
| Levante Axis: "Axis technology", opening from 2 s, left or right mounting, dual-motor use; no motor type | Re-verified | [E S14] |
| Inverter centrals: sensors inside the reduction box give direction and position; two sensors, LEDs ENCA and ENCB, lit according to the disc position | Re-verified (PDF text) | [E S15, S16] |
| Agility Legero manual: EA/EB encoder LEDs and motor capacitor terminal | Not re-verified (no text match in the extracted PDF) | [P R2 S4] |
| Agility Legero and Agility SP central pages; 3 A RMS / 5 A RMS current limits; "check stator resistance" | Not re-fetched | [P R2 S1, S2, S8] |

Conflicts between the earlier reports and how they are resolved:

- R1 marked every motor type "not stated". R2 and R3 established them from PPA pages, and this pass re-verified the technology-level statements. R2/R3 stand.
- R2 treated single-phase motors as fixed-speed. PPA's Legero text claims ramps [E S9], so speed can change near row edges. Fixed absolute-frequency bands are used only on the steady part of a row; the speed comes from an encoder when one is fitted [I].
- R2 suggested Híbrida uses 1,740 rpm motors. Mono operators list 1,740 rpm (BV Levante Mono [E S11]), but which operators the Híbrida central drives on the user's line is [Q4].
- R2 rated Axis "likely single-phase". No source says so; it stays unknown [Q3].
- R1 rated a shaft encoder a "strong fit" and R2 "drop as first choice". Both assumed a product-side encoder. As a temporary fixture the question becomes coupling access per operator type (section 2.4).

### 1.4 Family x motor type matrix (final)

| Jig family | Single-phase AC | Three-phase induction on inverter | BLDC | Confidence | Encoder in the DUT | Operators driven (examples) |
|---|---|---|---|---|---|---|
| Agility Legero | Yes | No | No | High [E S9] | Yes on digital/hybrid operators [E S9] | DZ Stark Legero, BV Potenza/Levante/Penta Legero [P R3] |
| Agility Híbrida | Yes | No | No | High for type [E S4] | Depends on the operator: analog, hybrid or digital [E S4] | Mono operators, for example BV Levante Mono [E S11], DZ Stark Mono [P R3] |
| Agility SP | Yes | No | No | High for type [E S1] | Not on analog-limit operators [E S13] | DZ Stark SP, BV Levante SP Mono [P R3] |
| Agility Axis | ? | ? | ? | Low | ? | Possibly Levante Axis Mono or Jetflex [E S14]; mapping [Q3] |
| Triflex Full Range | No | Yes | No | High [E S8] | Yes, two sensors in the gearbox [E S15] | Jetflex operators, for example BV Levante Jetflex [E S10] |
| Triflex Facility | No | Yes | No | High [E S5] | Yes [E S16] | Jetflex operators |
| Triflex Connect | No | Yes (standard: "AC motors") | Variants: Connect 24V, Connect Brushless | Medium [E S6, S7]; Brushless [P R2 S38] | Yes; 24V: encoder plus reeds [E S7] | [Q4] |
| Triflex Facility Axis | ? | Probably, as Facility | ? | Low | ? | [Q3] |
| Agility Cancela | n/a | n/a | Barrier Jetflex Brushless exists [P R2] | n/a | n/a | Out of scope (J8) |

### 1.5 Signal budget per motor type

| Quantity | Legero (2-pole, 3,480 rpm) | Mono and SP (4-pole, 1,740 rpm) | Jetflex on inverter | BLDC |
|---|---|---|---|---|
| Rotor frequency f_r | 58.0 Hz [E S9; I] | 29.0 Hz [E S11; I] | Up to 96.7 Hz at 5,800 rpm [E S10; I], lower during ramps | Up to 75 Hz at 4,500 rpm [E S12; I] |
| Slip at rating | 3.3 % (synchronous 3,600 rpm) [I] | 3.3 % (1,800 rpm) [I] | about 3 % [I] | None |
| Electrical lines | 60 Hz mains; magnetic force at 2 x 60 = 120 Hz [P R2 S28-S30] | 120 Hz | 2 x output frequency (up to 400 Hz) and the PWM carrier [Q12] | Pole pairs x f_r and harmonics [Q12] |
| Pairs to separate | 2 f_r = 116 Hz vs 120 Hz, 4 Hz apart: resolution below about 1.5 Hz needs windows of 1 s or longer [I] | 2 f_r = 58 Hz, far from 120 Hz | Track with the speed reference | Track with the speed reference |
| Output shaft | about 1.9 Hz at 1:30 [I] | about 1.0 to 1.3 Hz (1:30 or 1:23) [I] | about 3.2 Hz at 1:30 and full speed [I] | about 2.5 Hz [I] |
| Gear mesh | GMF = teeth x shaft frequency per stage; tooth counts unpublished [Q11] | same | same | same |
| Bearing tones | Geometry unpublished; small 7 to 9 ball bearings give roughly 3 to 5 x f_r, about 170 to 290 Hz [P R2, rule of thumb] | about 90 to 150 Hz | Variable | Variable |
| Impacts, gear faults | Broadband bursts, about 0.8 to 5 kHz in the published geared-motor case [P R2 S14] | same | same | same |
| Steady window in the jig | 10 s per direction, 3 cycles | SP: 10 s on, 10 s coast; Híbrida: as Legero | 1.27 s rows | n/a |

Consequences [I]: (1) the accelerometer chain needs a flat response to at least 5 kHz for impact and bearing work, which the mount, not the sensor, limits; (2) a low-band "zoom" path with about 0.8 Hz resolution is needed to separate 116 Hz from 120 Hz on Legero; (3) on inverter and BLDC drives every feature must be normalized to the measured speed (order domain); (4) Triflex rows are short, so their spectral resolution is coarser and their features rely more on encoder and current.

### 1.6 Revised seed fault list: PROPOSAL, to be confirmed with the user

No line data exists, so this list is a starting point to replace with the line's scrap and rework records [Q5]. It merges R2 section 2.2 with the jig-fixture encoder, the microphone and fixture-induced errors. "Line" is my estimate of how likely the fault is created or missed during assembly [I]. Channels: **I/V** mains current and voltage, **Acc** accelerometer, **Mic** microphone, **JE** jig encoder, **DE** DUT encoder (UART or tap), **PhI** motor phase current.

| # | Fault | Motor types | Line | Operator today | Best channel | Second | Feature to watch | Seed in Phase 1 |
|---|---|---|---|---|---|---|---|---|
| 1 | Capacitor wrong value, missing, weak or on the wrong winding | Single-phase | High | Slow start, hum | I/V | JE, Acc/Mic | Start current and time, PF, steady current, 120 Hz level | Yes: -20 % and -50 % capacitors |
| 2 | Lubrication missing or wrong; seal leak | All | High | Noise when severe | Acc/Mic | I/V (drag power), JE (coast-down) | Band energies, power, coast-down time constant | Yes: dry and half-filled gearbox |
| 3 | DUT encoder fault: channel missing, swapped, magnet gap, intermittent | Operators with an encoder | High | Invisible if the motor turns | DE vs JE | DE tap | Count ratio, direction, stalls | Yes: one channel open, larger gap |
| 4 | Gear tooth damage, burr, particle, bad nylon wheel | All | Medium | Rattle or grind when severe | Acc/Mic | JE (speed ripple at the gear order) | Kurtosis, crest factor, impact rate, mesh sidebands | Yes: filed tooth, grit in grease |
| 5 | Loose screw, gear on shaft, motor-to-gearbox fit, cover rattle | All | Medium | Sometimes heard or felt | Acc | Mic, JE | Impacts at reversal, 1x, 2x, 0.5x | Yes: loosened screws |
| 6 | Bearing damage or bad press fit | All | Medium | Only when advanced | Acc envelope (needs a mount usable to 3 to 5 kHz) | Mic | Envelope peaks, high-band energy | Yes: known-bad bearings |
| 7 | Motor does not turn or jams | All | Medium | Sees it | DE (not on SP), I/V | JE | Zero speed, locked-rotor current | Yes |
| 8 | Winding fault: shorted turns, high resistance | All | Medium | Weak, hot | I/V; PhI on inverters | Acc (2x-line sidebands) | Current, power, harmonics, phase imbalance | Only with a safe simulation (series resistor) |
| 9 | Rotor or fan unbalance; fan rubbing its cover | All, worst at 3,480 rpm | Medium | Feels vibration | Acc (1x) | Mic, JE (1x phase) | 1x amplitude | Yes: clip-on mass, offset cover |
| 10 | Friction clutch preload wrong (slips or locks) | DZ sliding | Medium | Hard to judge | JE on the output vs DE or motor-side speed, under a fixture brake load | I/V | Slip ratio vs torque | Yes, if the fixture can load the output |
| 11 | Excess backlash at the output | All | Medium | Play felt by hand | JE output + DE (reversal dead angle) | Acc (impact at reversal) | Dead angle, impact energy | Yes: worn gear |
| 12 | Hall sensor fault or wrong order | BLDC | Medium | Stutter | Hall tap, DC current ripple | Acc/Mic | Commutation sequence errors | When a BLDC family is confirmed |
| 13 | Cogging or magnet defect | BLDC | Low | Rough at low speed | JE (speed ripple) | PhI, Acc | Ripple at LCM(poles, slots) order [P R2 S32] | Later |
| 14 | Electronic brake weak or not acting | Agility | Low | Overshoot | JE (stop distance) | DE | Deceleration, stop distance | Maybe (central function) |
| 15 | Phase wiring or imbalance | Inverter | Low | Hard | PhI | Acc (2x drive frequency) | Current imbalance | When clamps exist |
| 16 | Limit reed or magnet misplaced | Hybrid, analog | Medium | Functional | None of these sensors (jig function) | n/a | n/a | No |
| 17 | Central board fault (relay, power stage, EEPROM) | Boards | Low | Functional | None (board test); relay chatter visible in I/V | n/a | n/a | No |
| 18 | Connector or cable intermittent | All | Medium | Rarely | I/V dropouts, DE gaps | Acc transients | Dropouts | Only with care |
| 19 | Thermal protector or overheating | All | Low | No | Not visible in 30 to 150 s | IR temperature trend | n/a | No |
| 20 | Wrong variant fitted (ratio, 127 V vs 220 V capacitor, motor speed) | All | Medium | Sometimes | JE (speed, count ratio), I/V | Acc (1x frequency) | f_r, counts per revolution, current | Yes: wrong parts |
| 21 | **Fixture-induced**: coupler misaligned, sensor loose or misplaced, clamp force low | Jig | n/a | n/a | Mount checks (gravity vector, tap response), coupler runout signature | n/a | Must not be counted as a product fault | Yes: deliberate bad mounts |

Faults most likely created on the line (1 to 6) split into electrical-with-symptom (1, 3), process (2, 5) and component damage (4, 6, 9). Mains I/V catches 1, 7, 8, 18 and 20 better than either requested sensor; Acc/Mic carry 2, 4, 5, 6, 9; the jig encoder is decisive for 3, 10, 11, 14 and 20 [I]. Rows 16, 17 and 19 are outside these sensors.

### 1.7 Viability and the meaning of "outperform the operator"

| Fault group | Viable? | Why |
|---|---|---|
| Gross: no motion, jam, wrong direction, wrong variant | Yes, already partly covered | Encoder and current give unambiguous numbers |
| Electrical with mechanical symptom: capacitor, winding, phase | Yes, strongest with I/V | Physics gives direct current and power changes [I] |
| Lubrication, looseness, unbalance, rubbing | Yes, with Acc or Mic | Standard condition-monitoring signatures; EOL practice uses band, order and envelope features [P R2 S13] |
| Gear tooth and bearing damage, early stage | Partly | Needs a mount band above 3 to 5 kHz and good baselines; small slow shafts give weak signals [I] |
| Clutch slip, backlash | Yes, only with the jig encoder on the output side | Needs two encoders that straddle the gear train [I] |
| Thermal, insulation, cosmetic, functional board faults | No | No symptom in these channels during the run |

Operational definition of "beats the operator" for this program [I]: on the agreed fault list, the detection rate of each class is at least the operator's, measured on the same blind seeded set, at a false-reject rate no higher than an agreed limit (for example 1 %), each with a stated confidence; and no class where the system is worse while the operator check is removed. The operator keeps the visual inspection.

Sample sizes, rule of three (zero events in n trials gives a 95 % upper bound of about 3/n) [I, standard statistics]: about 300 good units with no false reject bound the false-reject rate below 1 %; 29 seeded units per class with no miss support a detection rate of at least 90 %, 59 support 95 %. Mount and fixture variability adds variance, so these counts are per (model, fixture) stratum, not per program (section 5.10).

---

## 2. Sensor and signal choices

### 2.1 Accelerometer: parts and physical fit

| Part family | Interface | Range | Bandwidth, ODR | Noise | Fit here | Source |
|---|---|---|---|---|---|---|
| **ST IIS3DWB** (3-axis vibration sensor) | SPI | ±2/4/8/16 g | Up to 6 kHz flat, ODR 26.7 kHz; 3 KB FIFO, internal temperature sensor, self-test; 2.1 to 3.6 V; LGA 2.5 x 3 x 0.83 mm | 75 µg/√Hz 3-axis, 60 µg/√Hz single-axis | **Primary choice**: digital output (EMI tolerant), FIFO decouples timing, built-in self-test | [E S17, S18] |
| ADI ADXL1001 / ADXL1002 (1-axis, analog) | Analog | ±100 g / ±50 g | 11 kHz (-3 dB) | 30 / 25 µg/√Hz | Best band and noise, but needs an external 24-bit ADC and clean analog routing; single axis | [E S19] |
| ADI ADXL354/355 | Analog (354), SPI/I2C (355), 20-bit | ±2/4/8 g | Low band (ODR up to about 4 kHz, from memory [H]) | 22.5 µg/√Hz | Good for 1x, 2x line, slip bands; weak for impacts and bearings | [E S20] |
| ADI ADcmXL3021 (3 x ADXL1002 plus MCU, FFT, alarms) | SPI | ±50 g | Wide | Low | Off-the-shelf module; cost class higher; useful as a lab reference | [E S21] |
| Low-cost MEMS (LIS3DH, LIS2DW12, ADXL345 class) | I2C/SPI | ±2 to 16 g | ODR up to about 1.6 to 3.2 kHz (from memory) | Several hundred µg/√Hz (from memory) | Inadequate for impacts and bearings; RMS logger only | [I] |
| IEPE piezo accelerometer plus DAQ | IEPE | Up to hundreds of g | Tens of kHz | Very low | Lab reference in Phase 1 to validate the MEMS chain, not for the line | [I] |

Noise margin, worked [I]: a 1x vibration velocity of 0.71 mm/s RMS (the old ISO 10816-1 class I A/B boundary, quoted only as a scale [P R2 S24]) at 58 Hz is a = 2π · 58 · 0.71e-3 = 0.26 m/s² = 26 mg RMS; at 29 Hz it is 13 mg. The IIS3DWB floor in a 1.2 Hz analysis bin is about 75 µg x √1.2 = 82 µg, so the margin is 44 to 50 dB. The sensor is not the limit; the mount and the factory background are.

Range: start ±8 g and raise to ±16 g if the clipping gate (section 5.12) trips during the plugging reversals (forward to reverse with about 150 ms off on Pop tables) [I].

### 2.2 Accelerometer mounting as a quick-release jig fixture

The accelerometer goes on a new unit every cycle, so the mount is part of the measurement system. Every mount method trades frequency range against cycle time and repeatability. Anything softer than a stud, screw or bolt lowers the upper usable frequency; PCB Piezotronics gives about 1 to 3.5 kHz for clip mounts, depending on the clip and grease [E S22].

| Mount | Usable band (typical) | Repeatability | Cycle time | Fit for a product housing on a line |
|---|---|---|---|---|
| Stud into the housing | Highest | Best | Slow | **No**: needs a tapped hole in the product |
| Adhesive or wax | High (wax drops with temperature) | Medium | Slow, residue | No |
| Magnet on a ferrous spot | Medium (a few kHz) | Medium; tilts if the surface is curved | Fast | Only if a flat steel spot exists; PPA housings may be aluminium (DZ Stark SP is aluminium [E S13]) [H] |
| Clip on a bonded base | 1 to 3.5 kHz [E S22] | Good once the base is fixed | Fast | Only on the fixture, not on the product |
| **Sensor fixed on the clamp jaw or locating nest, pressed on the housing by the clamp** | 1 to 3 kHz class, depends on contact force and surface [I] | Good if force and contact point are controlled | No extra step (the clamp is the mount) | **Recommended** |
| Spring-loaded probe tip on a guided slide | About 1 to 2 kHz [I] | Medium; force varies with stroke | Fast | Second choice |
| Through the fixture plate (sensor studded on the plate under the unit) | Low to medium; plate modes dominate | Best (never moves) | None | Good complement: reference channel for floor vibration |

**Recommended arrangement [I]:**

1. A locating nest that indexes the operator housing in the same place every time, with a pneumatic clamp at a regulated pressure (record the pressure per run).
2. The IIS3DWB on a small rigid aluminium or steel block, studded to the clamp jaw, with a hard contact pad at the chosen point, radial to the motor; add a second sensor (or a 3-axis reading) to capture axial motion.
3. A second accelerometer studded to the fixture base plate as a background and floor-vibration reference.
4. A small solenoid tapper on the fixture that strikes the clamp block (or the housing) with a fixed energy before the motor starts.
5. Cables permanently connected: the quick-release is mechanical; the connector is not mated per unit.

Choose the contact point per operator type from Phase 0 tap tests on 3 units each [H]:

| Operator type | Candidate contact points | Notes |
|---|---|---|
| DZ sliding (motor plus worm gearbox, pinion output) | Gearbox housing near the worm bearing; motor end shield | Stiff cast parts; avoid thin covers |
| BV tilt (motor, reduction, screw spindle in a rail) | Reduction housing near the motor flange | Rail and spindle add their own modes if fitted [Q2] |
| Pivo swing (motor, reduction, arm) | Reduction housing | Arm resonances if fitted |
| Central alone on a jig motor | Jig motor mount | Then the jig motor is part of the fixture and only the central is under test [Q1] |

**Error-proofing and mount-quality checks, every run [I]:**

- Sensor present: SPI `WHO_AM_I` and the built-in self-test before the run [E S18].
- Orientation: the IIS3DWB measures DC, so the mean of each axis over the motor-off window is the gravity vector. Compare it with the reference vector of the fixture: an angle error above about 3 to 5° or a magnitude off 1 g by more than 2 % means a loose or misplaced sensor.
- Contact quality: the tapper impulse response gives the first contact resonance and its damping; a resonance shift of more than a set fraction, or a peak amplitude out of band, means a bad seat; re-clamp automatically once, then refuse the capture.
- Background: the REST rows (Pop) and the ready phase (Triflex) are motor-off windows inside the existing sequence [V `main/jiga_pop.c`, `main/jiga_triflex.c`]; their RMS gates the run if the floor is noisy.
- Clamp pressure switch or transducer: no capture below the pressure set point.

**Transfer-function variation and how to normalize it [I]:**

- The path from the gearbox to the sensor (contact stiffness, pad, clamp, local housing wall) acts as a filter H_mount(f) that changes a little on every mount. Treat it as a measured nuisance, not as unknown noise.
- Per run: the tap response gives |H_tap(f)| in the bands of interest. Store it with the run. Use it three ways: (a) as a gate (out-of-family tap response → re-mount), (b) as covariates in the model (tap band levels), (c) for band-wise normalization of the vibration features: band level minus the tap band level in dB, only in bands where the tap has enough energy.
- Per shift: a golden unit run (section 7.3) checks the full chain end to end. A reference shaker check of each sensor block at a fixed frequency and level (handheld calibrators exist at about 159.2 Hz, 10 m/s², from memory [H]) checks the sensor itself, separately from the mount.
- Fixture resonance: tap the empty fixture and the fixture with a unit clamped during commissioning; keep the first clamp-block and plate modes away from the bands used for decisions, or exclude those bands. Re-run after any fixture modification.

**Cables, connectors and sensor life [I]:**

- Use high-flex PUR cable rated for drag-chain cycles, strain relief at both ends, and a locking connector mated only at installation. Operators release the mechanical mount, never the connector.
- Industrial sensor connectors are rated for hundreds of mating cycles, far below one cycle per unit; pogo-pin or spring contacts reach tens of thousands to millions but need a protected design [I, verify per part].
- MEMS sensors survive high shock, but a dropped sensor block can shift its calibration: count drops via the accelerometer itself (peak above a shock threshold while no run is active) and trigger a shaker check.
- Count mount cycles per fixture in the record; schedule pad and clamp maintenance by count.

**Effect of mount-to-mount variability [I]:** it widens the good-unit distribution of every vibration feature. If it is a large part of the total spread, thresholds must be looser and fault separation falls. Phase 1 must quantify it with a gauge R&R that includes re-mounting (section 5.10), and the record carries `fixture_id`, `mount_id`, mount cycle count, clamp pressure, tap response and gravity vector so the models can separate mount effects from product effects (section 6.5).

### 2.3 Jig encoder: a temporary shaft coupling

The encoder is the easy part; reaching a shaft with a quick-release coupling on every unit is the design problem.

**Where a shaft can be reached:**

| Point | Access | What it measures | Fit |
|---|---|---|---|
| Output pinion of DZ sliding operators (Z14 or Z18 pinions are sold as spares [P R2 S37]) | Exposed by design: it must mesh with the gate rack | Output motion after the gearbox and clutch | **Best**: a fixture rack segment or a matching gear engages the pinion, encoder on that gear |
| Motor non-drive end (fan end) | The DZ parts list includes a fan and fan cover [P R2 S37]; whether the shaft end can be reached with the cover on is [Q6] | Motor speed and angle at high resolution | Good if reachable; contactless magnetic sensing preferred |
| BV tilt spindle end or carriage | Depends on whether the rail and spindle are fitted at the test stage [Q2] | Spindle rotation or carriage travel | Possible: coupler on the spindle end, or a linear encoder or draw-wire on the carriage |
| Pivo swing arm | Arm pivot | Output angle | Possible with an arm clamp; slow |
| Inside the gearbox | Not accessible | n/a | No; the DUT encoder already sits there [E S15, S16] |

**Coupling methods:**

| Method | Engagement | Errors it adds | Inertia and load | Wear | Verdict |
|---|---|---|---|---|---|
| Contactless magnetic: diametric magnet held on the shaft end by a push-on cap, sensor (AS5047P class, 14-bit, with A/B output, not verified here [H]) on the fixture 0.5 to 2 mm away | Push the cap on, bring the sensor head on a slide | 1x angle error from magnet offset; no backlash; tolerant of misalignment within the sensor's spec | Cap and magnet a few grams: negligible | Cap fit wears; magnet does not | **Best for a motor end** if reachable |
| Bellows or zero-backlash jaw coupling on a shaft-end adapter, encoder on a sliding carriage | Adapter onto a flat or a keyed shaft end | 1x and 2x speed ripple if the axes are offset; small torsional compliance | About 1e-6 to 1e-5 kg·m² (encoder plus coupling) [I] | Adapter bore wears | Good if the shaft end has a flat or key |
| Gear or rack engagement on the DZ output pinion | Fixture gear swings in to mesh, spring-preloaded | Mesh backlash of the fixture gear (use an anti-backlash split gear); tooth-pass ripple | Small; can also host a brake load for slip tests | Fixture gear wears: plan a replacement interval | **Best for DZ**; enables clutch-slip and backlash tests |
| Spline or drive-dog adapter on an output feature | Axial push | Spline clearance appears at every reversal | Small | Spline wear | Acceptable for speed, not for backlash |
| Friction wheel on a round surface | Spring preload | Slip, wheel wear, diameter tolerance | Drag torque from the preload | High | **Drop** as a reference |
| Optical tachometer (reflective mark, laser) | Mark per unit | 1 pulse per revolution only | None | Mark is a consumable | Speed check only |

Added inertia, worked [I]: a 50 g aluminium coupling of 10 mm radius has J = 0.5 · 0.05 · 0.01² = 2.5e-6 kg·m². A fractional-horsepower induction rotor is in the 1e-4 to 1e-3 kg·m² range (order of magnitude, [H] confirm with the motor data), so the coupling adds well under 3 % and its effect on start-up and coast-down time is below the expected unit-to-unit spread. A magnetic cap adds less. Drag of a friction wheel, by contrast, biases the coast-down directly.

Coupler error budget to measure at commissioning [I]:

- Runout and offset: measure the 1x and 2x ripple of the encoder speed on a reference motor with known low unbalance, at two coupler orientations. The coupler's 1x signature must be well below the fault signatures it could mimic (unbalance, misalignment).
- Backlash of the coupler itself: reverse a locked reference shaft and read the dead angle. It must be small compared with the gearbox backlash limit before backlash can be a feature.
- Slip: compare the fixture gear count with the DUT encoder count over many strokes on a golden unit; the ratio spread is the measurement floor for clutch slip.

Fixture cycle time and wear [I]: engaging a cap or a swing-in gear takes about 1 to 3 s if it is part of the clamp motion and 5 to 15 s if manual. At 2 engagements per unit and a few hundred units per day the coupler sees about 100,000 cycles per year: log the cycle count per coupler ID, and track the golden-unit count ratio and ripple as a wear indicator (section 7).

Safety: a coupler on a shaft at 3,480 rpm, or a swinging gear at the output, is a rotating hazard. Guarding and interlocks must follow NR-12, the Brazilian machinery safety rule [E S39]: fixed or interlocked guards around the coupler, release only at zero speed (the FE reads zero speed from the encoder before it allows unclamping), and a two-hand or light-curtain start if the clamp moves. The mains-powered unit also needs an electrical safety review (section 2.10).

Electrical interface [I]: prefer a differential (RS-422) line-driver encoder on shielded twisted pair, received by an RS-422 receiver at the FE. Decode A/B in hardware with PCNT (quadrature mode, glitch filter, accumulator to extend the 16-bit counter) [E S28]. Never connect 5 V or 12 V encoder outputs directly to ESP32 GPIOs.

### 2.4 DUT encoder and the jig-link bytes the Prog ignores

Bytes already captured and dropped:

| Family | Frame | Used today | Captured but unused | Notes |
|---|---|---|---|---|
| Pop (Legero, Híbrida, Axis, SP) | 13 bytes declared; accepted at the 12th byte, no checksum | `[4]`,`[5]` = 'O','K' after CONFIG; `[9]` 8-bit encoder | `[3]`, `[6]`, `[7]`, `[8]`, `[10]`, `[11]`; `[12]` is never read | [V `docs/jiga-protocol.md` 4.4; `JIGA_POP_RESP_ACCEPT_LEN 12` in `main/jiga_wire.h`] |
| Triflex (17 or 19 bytes, checksum and stop checked) | `[5]<<8 | [6]` encoder | `[3]`, `[4]`, `[7]` to `[14]` (the original stores them as `StJiga0..3`, `AD_Tst_Cp`, `TxJiga`), and `[15]`, `[16]` in 19-byte frames | [V `docs/jiga-protocol.md` 4.3; `jiga_wire_triflex_encoder()`] |

`AD_Tst_Cp` reads like an analog test value; whether it is a current, the bus-capacitor voltage or something else is unknown [I, Q7]. The inverter centrals already sense motor current (they trip on overcurrent) [P R2 S1], so the data exists inside the DUT. The connect protocol's status reply carries overheat, low and high voltage, overcurrent and encoder-failure bits [V `docs/connect-protocol.md` lines 272-273], but that dialect cannot run during a jig session on the same UART [V `.kiro/steering/tech.md`].

How to capture them:

- **Phase 0a, no firmware change:** a Saleae capture on UART2 TX and RX during a jig run per family, decoded with a Python script like `docs/protocol-analizer/analyze_selector_capture.py`. The same capture answers J1 and J6 (timing) at no extra cost.
- **Phase 0b, small firmware change:** a per-run trace in `jiga_link.c`: every accepted `jiga_response_t` plus row-change events, kept in a static buffer and served by a read-only admin endpoint (section 3.3).

DUT A/B tap (Phase 1b): a T-adapter cable between the operator's encoder harness and the central, with a buffer that does not load the DUT signals (comparator or opto input, about 10 kΩ or more), gives the DUT's own encoder at full rate on PCNT. The disc carries two sensors [E S15] and the Full Range default start-speed zone is 4 pulses [P R2 S1], which suggests a low count per revolution. Levels, pull-ups, supply (the Full Range supplies 15 V to accessories [E S8]) and the counts per revolution are [Q8].

### 2.5 Mains current and voltage; motor phase current

| Motor type | What to measure | Sensor | Signals and features |
|---|---|---|---|
| Single-phase AC (Legero, Híbrida, SP) | Mains current and voltage at the DUT outlet (the central's own draw is small next to the motor's, [I]) | Split-core current transformer on the live conductor (10 or 20 A range to keep the start and reversal peaks out of saturation) plus a small isolating transformer for voltage | Irms per segment, start and reversal peaks, time to steady current, active power, power factor, harmonics h3 to h7, current sidebands at f_line ± k·f_r |
| Three-phase on inverter (Triflex) | (a) mains input power: load proxy only, because the DC bus decouples the motor; (b) motor phase currents | (a) as above; (b) two isolated Hall clamp sensors on two motor leads (the third current is the negative sum) with a bandwidth well above the PWM carrier | (a) power per row; (b) current RMS per phase, imbalance, ripple, sidebands around the drive frequency |
| BLDC 24 V (Connect 24V) | DC input current | Shunt plus a current-sense amplifier with PWM rejection | Torque ripple, commutation pattern |

Signal chain [I]:

- ADC: a 2-channel 24-bit audio-class ΔΣ ADC on I2S (for example a PCM1808-class part, not verified [H]) samples V and I at 48 kSPS with built-in anti-alias decimation and DMA, with no per-sample interrupt. Its DC-blocking high-pass is harmless at 50/60 Hz. Current signature analysis needs 60 dB or more of dynamic range for sidebands; the ESP32's internal SAR ADC (about 9 to 10 effective bits) is enough for RMS, power and the start transient but not for sidebands.
- Burden and bias: the CT secondary into its burden resistor gives about ±1 V at full scale; the ADC input is differential, so no mid-rail bias network is needed.
- Calibration: one reference measurement per channel at commissioning with a calibrated power meter; store gain and phase per sensor serial (`cal_id`).
- Safety: the CT and the transformer provide the isolation; nothing in the FE touches a mains conductor. The jig's own power switching of the DUT (the jig variant of the selector board fits a relay RL1, mounted "only on the jigs" [V `docs/sch/Novo Prog.pdf` revision note]) is where the CT goes [H].

### 2.6 Microphone

- Why it matters now: it is the only vibration-type channel with no per-unit mounting step, so it has no mount wear and no operator placement error. The published geared-motor EOL study preferred acoustic measurement for time and variant reasons and reports that most disturbances can be handled, while hammer blows and compressed air cause problems [E S23].
- Parts [I, not verified here]: a digital MEMS microphone with I2S output (24-bit, flat to about 20 kHz) or PDM output. Both ESP32 and ESP32-S3 support I2S PDM receive [V `soc_caps.h` `SOC_I2S_SUPPORTS_PDM_RX` for both targets].
- Placement: on a fixed boom at a fixed distance (for example 50 to 100 mm) and angle from the gearbox, inside a partial hood lined with absorber. A second microphone outside the hood measures the background, to gate runs or to subtract a noise estimate.
- Rate: 48 kSPS mono covers the 0.8 to 5 kHz impact band [P R2 S14] with margin.
- Limits: room reflections and neighbouring stations change the background; the hood and the gate are mandatory. Sound pressure falls with distance, so the boom position must be fixed mechanically and recorded.

### 2.7 Temperature, humidity, supply covariates

| Quantity | Sensor | When | Use |
|---|---|---|---|
| Ambient temperature and RH | I2C sensor at the station (SHT4x class, not verified [H]) | Run start and end | Covariates for lubricant viscosity, nylon moisture, mount behaviour |
| Motor housing temperature | Non-contact IR thermopile at a fixed spot, or a contact NTC in the clamp pad | Run start and end | Separates cold units (first of the shift, stored outdoors) from warm ones |
| Sensor die temperature | IIS3DWB internal temperature sensor [E S18] | Every run | Mount temperature proxy |
| Mains Vrms and frequency | The I/V channel | Every segment | Torque and slip depend on voltage; frequency sets the 2x-line band |
| Clamp pressure | Pressure transducer on the clamp line | Every run | Mount covariate and gate |

None of these detects a fault in a 30 to 150 s run; all of them reduce false rejects by explaining variation (section 7.6).

### 2.8 Selection per motor type

| Motor type | Must have (Phase 1) | Should have | Optional | Justification |
|---|---|---|---|---|
| Single-phase AC (Legero, Híbrida, SP) | Mains I/V; clamp-integrated accelerometer; DUT bytes | Microphone; jig encoder on the output (DZ) | Motor-end magnetic encoder if the shaft is exposed; DUT A/B tap | Near-constant speed per steady row, so absolute bands work; the capacitor and winding show in current; the long Legero and SP rows give good spectral resolution |
| Three-phase induction on inverter (Full Range, Facility, Connect) | A speed reference (jig encoder or DUT tap); accelerometer | Motor phase current (Hall clamps) | Microphone | Speed varies per row, so order normalization needs a speed reference; mains current says little about the motor behind the DC bus; 1.27 s rows |
| BLDC (no jig family confirmed) | Hall-signal tap; DC input current | Accelerometer with orders | Jig encoder | Commutation and cogging signatures depend on pole and slot counts [P R2 S32] [Q12] |

### 2.9 Analog front end, anti-aliasing, sample rates, ADC/ISR/DMA strategy

| Channel | Rate | Anti-alias | Transfer to memory | CPU events |
|---|---|---|---|---|
| IIS3DWB, 3 axes | 26.7 kHz ODR, 6 kHz band [E S17] | Inside the sensor | SPI at 8 to 10 MHz, FIFO continuous mode, watermark of 256 words; INT1 wakes the drain task, which reads the FIFO status then the words in DMA bursts | About 104 watermark events/s [I: 26,667 / 256] |
| ADXL1002 (option) | 64 kSPS ΔΣ ADC | ADC digital filter plus a 1st-order RC at the input | SPI or I2S DMA | Per DMA buffer |
| Jig encoder | Edges up to about 100 to 250 kcounts/s (1,000 PPR x 4 at 25 to 58 rev/s) [I] | RS-422 receiver, RC 1 kΩ/100 pF, PCNT glitch filter about 1 µs | PCNT counts in hardware; a 2 kHz `gptimer` ISR latches count and time | 2,000 ISR/s |
| DUT A/B tap | Low (a few kHz at most) [I] | Comparator with hysteresis | PCNT | Same timer as above |
| Mains V and I | 48 kSPS stereo, 24-bit | ΔΣ decimation filter in the ADC | I2S DMA | Per DMA buffer (for example every 5 ms) |
| Microphone | 48 kSPS | PDM decimation in the I2S peripheral | I2S DMA | Per DMA buffer |
| Temperature, RH, pressure | 1 reading per run edge | n/a | I2C, blocking about 10 ms | Outside capture windows |
| Jig UART tap (FE only) | 9,600 baud, both directions | n/a | UART RX ring buffers | Per frame |

Notes on the accelerometer path [I unless marked]:

- FIFO depth: 3 KB [E S18] holds about 512 three-axis samples (6 data bytes each), about 19 ms at 26.7 kHz; the 9-bit watermark field `WTM[8:0]` [E S18] allows up to 511 words. A watermark of 256 leaves about 9.6 ms of slack for the drain task. ST forum examples use 256 [E S41].
- Burst reads: each FIFO word is a tag byte plus 6 data bytes. Whether the address rolls over so that many words can be read in one SPI transaction must be confirmed in the datasheet [H]. If not, reading 256 words as 256 separate transactions would cost too much CPU, and the design would read untagged or use a sensor with plain burst reads.
- Overrun: the FIFO status reports an overflow flag; any overflow marks the segment invalid (quality gate), it is never silently patched.
- Flash stalls: a flash erase or write disables the cache and can stall code running from flash for tens of milliseconds, longer than the FIFO depth. Rule: no NVS, OTA, SPIFFS or record writes during a capture window; the existing firmware already refuses OTA, format and reboot during a run [V `.kiro/steering/tech.md`; `main/admin_api.c` `claim()`].

### 2.10 Cabling, shielding, grounding and EMI on a factory line

- Inverter drives switch the motor leads with high dv/dt. Keep sensor cables at least 10 to 20 cm from motor leads, cross them at right angles and never bundle them [I].
- Keep SPI short: the FE board sits on the fixture within about 30 cm of the accelerometer; beyond that, put the sensor's own small board on the sensor and send data over a differential link (RS-485, CAN or Ethernet) [I].
- Shields: bond digital-cable shields 360° at the FE enclosure; for low-level analog lines bond at one end to avoid ground-loop currents [I].
- Ground loops and safety: the DUT is mains-powered. Its UART ground, its chassis and the sensor mounts can sit at different potentials, and whether the central's logic ground is isolated from mains is unknown [H]. Isolate the FE's UART tap with a digital isolator, insulate the sensor blocks from the DUT housing (insulating pad, isolated sensor supply), and keep the CT and voltage transformer as the only links to the mains side [I].
- ESD: operators handle the sensor blocks; add TVS protection on every external line and use ESD-rated connectors [I].
- Radio: Wi-Fi and other radios do not disturb wired digital sensors; wired Ethernet for the FE avoids Wi-Fi throughput limits for raw data (section 5.4) [I].
- Measurement equipment touching mains-powered DUTs is normally designed to the IEC 61010-1 family; confirm with the safety reviewer [I, not fetched].

---

## 3. Implementation design on the Prog firmware

### 3.1 Architecture options and the choice

| Option | Description | Prog firmware change | Prog hardware change | Verdict |
|---|---|---|---|---|
| A. In-Prog acquisition | Sensors wired to the Prog PCB; acquisition and features in the Prog firmware | Large | New connector and routing, probably a respin (pins, section 3.2) | Not chosen: pins, RAM and EMI coupling into the jig controller |
| **B. Jig-side sensor front end (FE)** | A sensor board with its own MCU on the fixture; it samples, extracts features, keeps raw data and reports to the Prog and the collector | Small (phase events, DUT trace, result relay) | None | **Chosen** |
| C. PC-based DAQ | USB DAQ and Python on the line PC | None | None | Phase 1 bench and lab reference only |

### 3.2 Hardware block diagram and pin maps

```
                 Factory LAN (Wi-Fi or Ethernet)
   Stinger ----HTTP----+----------------------+------------------- Collector PC / NAS
   (/iniciar, /status) |                      |  UDP events, HTTP      (records, labels, models)
                       |                      |
               +-------+--------+   UART2 9600 8N1   +-----------------+
               |  Prog (jig     |<------------------>|  Central (DUT)  |---- motor + gearbox
               |  controller)   |   (passive,        +-----------------+       |      |
               |  ESP32-WROOM-32D|   isolated tap)          ^ mains (CT, V)     |      | output pinion /
               +-------+--------+        |                  |                   |      | spindle / arm
                       | UART1           v                  |                   |      |
                   selector     +--------------------------------------+        |      |
                                |  Sensor front end (FE), on the jig   |<-------+      |
                                |  ESP32-S3-WROOM-1 N16R8              |  accel block on clamp jaw (SPI)
                                |  SPI2: IIS3DWB (+ base-plate ref)    |  jig encoder (RS-422 -> PCNT)
                                |  I2S0: MEMS mic (PDM)                |<--------------+
                                |  I2S1: 24-bit stereo ADC (V, I)      |  DUT A/B T-adapter (opt.)
                                |  PCNT0: jig encoder, PCNT1: DUT tap  |  tapper solenoid, clamp
                                |  UART1/2 RX: jig link tap (isolated) |  pressure, fixture switches
                                |  I2C: T/RH, IR temp; SD card; W5500  |
                                +--------------------------------------+
```

GPIO use on the Prog today (every pin the firmware drives):

| GPIO | Function | Evidence | Schematic net (V1.3 text extraction) |
|---|---|---|---|
| 0 | Boot / download switch | [V schematic] | `GPIO0`, switch SW2 [V] |
| 1 / 3 | UART0 console, programming header | [V `sdkconfig` `CONFIG_ESP_CONSOLE_UART_NUM=0`] | `TXD0` / `RXD0` to `GPIO1` / `GPIO3` [V] |
| 4 | ENC28J60 INT | [V `main/ethernet_manager.c`] | `INT` [V] |
| 5 | ENC28J60 CS (strapping pin) | [V same] | `CS` [V] |
| 16 / 17 | UART2 RX / TX to the central | [V `main/selector_bridge.c`] | `LTE_RX` / `LTE_TX` [V] |
| 18 / 19 / 23 | ENC28J60 SCLK / MISO / MOSI, host 2 = `SPI3_HOST` | [V `main/ethernet_manager.c`; IDF `hal/spi_types.h`] | `CLOCK` / `MISO` / `MOSI` [V] |
| 21 | Not used by firmware | [V grep] | Net `RST` appears on module pin 33 (IO21) and at the ENC28J60 `RESET` pin: probably the Ethernet chip reset [V text; H] |
| 25 / 26 | UART1 TX / RX to the real selector | [V `main/selector_bridge.c`] | No net label found in the text: routing unknown [H] |
| 32 | ETH LED, active low (named `MQTT_LED_PIN` in `ota_button.c`) | [V `main/main.c`, `main/ota_button.c`] | `GPIO32` [V] |
| 33 | Wi-Fi LED, active low | [V same] | `GPIO33` [V] |
| 34 | PROG / OTA button, input only, external pull-up | [V `main/ota_button.c`] | `GPIO34`, button `PROG`, 2.2 kΩ [V] |

Spare candidates for option A: 13, 14, 22, 27 (I/O) and 35, 36, 39 (input only, no internal pull-ups) [E S26]. GPIO2, 12 and 15 are strapping pins (GPIO12 sets the flash voltage at reset) and are avoided [E S26]. Avoid interrupts on GPIO36 and GPIO39 when the ADC is used (ESP32 erratum referenced by the IDF GPIO page) [E S26]; Wi-Fi power save is already off in this firmware (`esp_wifi_set_ps(WIFI_PS_NONE)`) [V `main/wifi_manager.c` line 214]. Seven clean pins cover one SPI accelerometer (4 plus INT) and one encoder (2), nothing more. That, and the unknown PCB routing [H], is why option B was chosen.

### 3.3 New modules and public APIs

Conventions followed [V `.kiro/steering/tech.md`, `structure.md`]: one `.c`/`.h` pair per module in `main/`, a purpose comment, `#define TAG`, `ESP_LOGx` only, include guards `NAME_H`, module prefix on public functions, Allman braces, 4-space indent, handlers through `http_log_register()` and `http_log_set_status()`, pure-C cores with host tests in `tests/` run by `tests/run_host_tests.ps1`. The pure-C modules are shared with the FE firmware (a separate ESP-IDF project), which also reuses `jiga_wire.c` to decode the traffic it sniffs.

| Module | Pure C | Where | Purpose | Host test |
|---|---|---|---|---|
| `jiga_run.h` (extended) | yes | Prog, FE | Adds the row and phase fields to `jiga_out_t` | `tests/test_jiga.c` (existing suites keep passing) |
| `jiga_seg.h/.c` | yes | Prog, FE | Maps (test, request) to a segment kind; builds segment boundaries from row events | new `test_seg()` |
| `jiga_trace.h/.c` | yes | Prog | Compact per-run log of DUT frames and row events in a caller-owned buffer | new `test_trace()` |
| `jiga_rec.h/.c` | yes | Prog, FE | Run record encoder and decoder (TLV blocks, CRC32) | new `test_rec()` |
| `jiga_feat.h/.c` | yes | FE (Prog in option A) | Streaming features: moments, bands, zoom band, envelope, speed, current | new `test_feat()` with synthetic signals |
| `jiga_judge.h/.c` | yes | FE, collector reference | Quality gates, scoring against a profile, verdict and a short reason | new `test_judge()` |
| `jiga_fe.h/.c` | no | Prog | UDP client of the FE: run start, row events, run end, result wait with timeout | bench and HIL |
| `jiga_store.h/.c` | no | Prog | Signed artifact slots and a small record ring in the existing `spiffs` data partition, raw `esp_partition_*` access | bench |
| Admin endpoints in `admin_api.c` | no | Prog | Read-only trace and record export; artifact upload and status | bench |

**`jiga_run.h` extension** (additive; the steppers fill the new fields in `fill_out()`):

```c
typedef enum
{
    JIGA_PHASE_READY = 0, /* Triflex ready phase, CmdJiga 0 */
    JIGA_PHASE_CYCLE,     /* a row of the cycle table */
    JIGA_PHASE_FINAL,     /* Pop final rows (END_STROKE, CONFIG) */
    JIGA_PHASE_DONE       /* state is PASS or FAIL */
} jiga_phase_t;

typedef struct
{
    /* ... existing fields: state, reason, family, req, stop_len, stop[2], cycle ... */
    jiga_phase_t phase;
    uint8_t row;    /* index in the cycle or final table */
    bool moving;    /* the request commands the motor (Pop: cmd1 0, 1 or 7; Triflex: def->steps[].moving) */
} jiga_out_t;
```

**`jiga_seg.h`:**

```c
#ifndef JIGA_SEG_H
#define JIGA_SEG_H
#include "jiga_run.h"

typedef enum
{
    JIGA_SEG_NONE = 0, JIGA_SEG_REST, JIGA_SEG_CONFIG, JIGA_SEG_FWD, JIGA_SEG_FWD_FAST,
    JIGA_SEG_REV, JIGA_SEG_REV_FAST, JIGA_SEG_OFF, JIGA_SEG_END_STROKE
} jiga_seg_kind_t;

typedef struct
{
    jiga_seg_kind_t kind;
    uint8_t cycle;
    uint8_t row;
    uint8_t cmd1, cmd2;
    int64_t t_start_us;  /* time the first request carrying this command was written */
    int64_t t_end_us;    /* 0 while open */
} jiga_seg_t;

/* Pop: cmd1 1 -> FWD, 0 -> REV, 2 -> OFF, 11 -> REST, 6 -> CONFIG, 7 -> END_STROKE.
 * Triflex set 10: 0x04 FWD, 0x14 FWD_FAST, 0x08 REV, 0x18 REV_FAST, 0x00 REST.
 * Triflex set 20 (mirrored, J12/J13): 0x04 FWD, 0x0C FWD_FAST, 0x10 REV, 0x18 REV_FAST, 0x00 REST. */
jiga_seg_kind_t jiga_seg_kind(jiga_test_t test, const jiga_request_t *req);
const char *jiga_seg_name(jiga_seg_kind_t kind);
#endif /* JIGA_SEG_H */
```

Treating Pop `cmd1 = 7` (END_STROKE, "advance to the end of stroke") as a motor command is an inference from the jig study's comment [V `docs/jiga-protocol.md` 3.2.1, marked inferred there]; confirm on the bench [H].

**`jiga_trace.h`** (Phase 0b; the buffer is static in `jiga_link.c`, 40 KB covers the 152 s SP worst case, see below):

```c
#ifndef JIGA_TRACE_H
#define JIGA_TRACE_H
#include <stddef.h>
#include <stdint.h>
#include "jiga_run.h"
#include "jiga_wire.h"

#define JIGA_TRACE_MAGIC 0x52544A50u /* "PJTR" little-endian */

typedef struct
{
    uint8_t *buf;          /* caller-owned */
    size_t cap;
    size_t len;
    uint32_t frames;       /* accepted frames seen */
    uint32_t dropped;      /* frames not stored because the buffer was full */
    int64_t t0_us;         /* run start */
    int64_t t_last_us;
    uint8_t prev[JIGA_MAX_FRAME];
    uint8_t prev_len;
} jiga_trace_t;

void jiga_trace_init(jiga_trace_t *t, uint8_t *buf, size_t cap, int64_t t0_us, jiga_test_t test);
/* One accepted response. Stored as: dt_ms (u8, 255 = escape followed by u16), changed-byte mask
 * (u24, bit i = raw[i] differs from the previous frame), then the changed bytes. */
bool jiga_trace_frame(jiga_trace_t *t, int64_t now_us, const jiga_response_t *r);
/* A request whose command differs from the previous one (the segment boundary). */
bool jiga_trace_row(jiga_trace_t *t, int64_t now_us, const jiga_out_t *out);
/* Run end: result and reason are appended; the buffer is then read-only until the next init. */
void jiga_trace_end(jiga_trace_t *t, int64_t now_us, bool pass, const char *reason);
/* Decoder used by host tests and the collector reference implementation. */
size_t jiga_trace_decode(const uint8_t *buf, size_t len, void (*on_frame)(void *, int64_t, const uint8_t *, uint8_t),
                         void (*on_row)(void *, int64_t, uint8_t, uint8_t, uint8_t, uint8_t), void *ctx);
#endif /* JIGA_TRACE_H */
```

Size estimate [I]: header, encoder and checksum bytes change on most frames, the unknown bytes probably rarely; an entry is about 1 (dt) + 3 (mask) + 2 to 4 changed bytes = 6 to 8 bytes. SP: 152 s x about 35 frames/s = 5,300 frames x 7.5 B = 40 KB; Legero: 63 s, about 17 KB; Triflex: about 30 to 60 s, 10 to 20 KB (17 to 19 byte frames, so masks of 3 bytes). When the buffer fills, `dropped` counts the rest and the segment summary still closes; a full buffer never blocks the link.

**`jiga_rec.h`** (run record used on the FE and by the Prog's store; layout in Appendix C):

```c
#ifndef JIGA_REC_H
#define JIGA_REC_H
#include <stddef.h>
#include <stdint.h>

#define JIGA_REC_MAGIC 0x31524A50u /* "PJR1" */
#define JIGA_REC_SCHEMA 1

typedef enum
{
    JIGA_BLK_META_JSON = 0x01, JIGA_BLK_SEGMENTS = 0x02, JIGA_BLK_DUT_TRACE = 0x03,
    JIGA_BLK_ACC_FEAT = 0x10, JIGA_BLK_ACC_PSD = 0x11, JIGA_BLK_ACC_RAW = 0x12, JIGA_BLK_MOUNT = 0x13,
    JIGA_BLK_ENC_FEAT = 0x20, JIGA_BLK_ENC_TRACE = 0x21, JIGA_BLK_DUT_TAP = 0x22,
    JIGA_BLK_CUR_FEAT = 0x30, JIGA_BLK_CUR_RAW = 0x31, JIGA_BLK_MIC_FEAT = 0x40, JIGA_BLK_MIC_RAW = 0x41,
    JIGA_BLK_ENV = 0x50, JIGA_BLK_QUALITY = 0x60, JIGA_BLK_VERDICT = 0x70, JIGA_BLK_END = 0x7F
} jiga_blk_t;

typedef struct
{
    uint8_t *buf;
    size_t cap;
    size_t len;
    uint32_t crc_all; /* running CRC32 over everything written */
} jiga_rec_t;

void jiga_rec_init(jiga_rec_t *r, uint8_t *buf, size_t cap, const uint8_t run_uuid[16]);
bool jiga_rec_block(jiga_rec_t *r, jiga_blk_t type, uint8_t version, const void *payload, uint32_t len);
bool jiga_rec_finish(jiga_rec_t *r); /* appends JIGA_BLK_END with the total length and CRC */
uint32_t jiga_rec_crc32(uint32_t crc, const void *data, size_t n);
#endif /* JIGA_REC_H */
```

**`jiga_feat.h`** (no allocation inside; the caller provides work buffers; float32 because the ESP32 FPU runs float FFTs faster than int16 ones, 113,205 vs 226,154 cycles for 1,024 points [E S30]):

```c
#ifndef JIGA_FEAT_H
#define JIGA_FEAT_H
#include <stdbool.h>
#include <stdint.h>

#define JIGA_FEAT_BANDS 28      /* 1/3-octave bands 20 Hz .. 10 kHz, clipped at the usable band */
#define JIGA_FEAT_ORDERS 8      /* 0.5, 1, 1.5, 2, 3, 4, 5, 6 x f_r */
#define JIGA_FEAT_ZOOM_BINS 1024

typedef struct
{
    float fs_hz;                /* measured, not nominal (ODR estimated from FIFO timestamps) */
    float band_lo_hz, band_hi_hz; /* usable band from the mount check */
    float line_hz;              /* measured mains frequency */
} jiga_feat_cfg_t;

typedef struct            /* streaming moments, one axis */
{
    double n, s1, s2, s3, s4;
    float peak_pos, peak_neg;
    uint32_t impacts;       /* samples above k x running RMS, debounced */
} jiga_mom_t;

typedef struct            /* per segment, per axis */
{
    float mean_g, rms_g, peak_g, crest, kurtosis, skew;
    float band_db[JIGA_FEAT_BANDS];
    float order_db[JIGA_FEAT_ORDERS];
    float line2x_db, line4x_db;         /* from the zoom spectrum */
    float env_order_db[JIGA_FEAT_ORDERS]; /* envelope spectrum at shaft orders */
    float jerk_rms;
    uint32_t impacts;
} jiga_acc_feat_t;

typedef struct
{
    float speed_mean_rpm, speed_cv;     /* coefficient of variation in the steady part */
    float t_rise_s;                     /* 10 % to 90 % of steady speed */
    float tau_coast_s;                  /* exponential fit on OFF rows */
    float stop_counts;                  /* counts after the OFF command */
    float ripple_order_db[JIGA_FEAT_ORDERS];
    float dut_ratio, dut_ratio_dev;     /* DUT counts per jig-encoder revolution */
    float reversal_dead_deg;            /* output dead angle at reversal */
} jiga_enc_feat_t;

typedef struct
{
    float irms_a, vrms_v, p_w, pf, thd;
    float i_peak_start_a, t_settle_s;
    float h_db[4];                      /* h3, h5, h7, h9 */
    float sideband_db[JIGA_FEAT_ORDERS]; /* at f_line +/- k f_r */
} jiga_cur_feat_t;

void jiga_mom_reset(jiga_mom_t *m);
void jiga_mom_push(jiga_mom_t *m, const float *x, uint32_t n);
void jiga_feat_psd_to_bands(const jiga_feat_cfg_t *c, const float *psd, uint32_t nbins, float df, float f_r,
                            jiga_acc_feat_t *out);
float jiga_feat_coast_tau(const float *t_s, const float *rpm, uint32_t n);
#endif /* JIGA_FEAT_H */
```

**`jiga_judge.h`** (gates, score, verdict; the profile comes from a signed artifact, never from NVS):

```c
#ifndef JIGA_JUDGE_H
#define JIGA_JUDGE_H
#include <stdbool.h>
#include <stdint.h>

#define JIGA_JUDGE_MAX_FEAT 48
#define JIGA_JUDGE_REASON_LEN 48 /* matches char reason[48] in jiga_link.c */

typedef enum { JIGA_MODE_OFF = 0, JIGA_MODE_SHADOW, JIGA_MODE_ASSIST, JIGA_MODE_ENFORCE } jiga_mode_t;
typedef enum { JIGA_Q_OK = 0, JIGA_Q_NO_SENSOR, JIGA_Q_SELFTEST, JIGA_Q_MOUNT, JIGA_Q_OVERRUN,
               JIGA_Q_CLIP, JIGA_Q_AMBIENT, JIGA_Q_ENCODER, JIGA_Q_SUPPLY, JIGA_Q_TIMEOUT } jiga_quality_t;
typedef enum { JIGA_V_NA = 0, JIGA_V_PASS, JIGA_V_FAIL } jiga_verdict_t;

typedef struct
{
    char model_key[24];       /* for example "LEGERO_V2/DZ_STARK" */
    char fixture_type[16];
    uint16_t nfeat;
    uint16_t feat_id[JIGA_JUDGE_MAX_FEAT];
    float mean[JIGA_JUDGE_MAX_FEAT];
    float inv_chol[JIGA_JUDGE_MAX_FEAT * (JIGA_JUDGE_MAX_FEAT + 1) / 2]; /* packed lower triangle of L^-1 */
    float d2_limit;           /* Mahalanobis squared distance limit */
    float z_limit;            /* per-feature limit used for the explanation */
    jiga_mode_t mode;
} jiga_profile_t;

typedef struct
{
    jiga_quality_t quality;
    jiga_verdict_t verdict;
    float d2;
    uint16_t top_feat[3];
    float top_z[3];
    char reason[JIGA_JUDGE_REASON_LEN]; /* ASCII, for example "vibration 2x line high (fwd c2)" */
} jiga_judgement_t;

/* x: feature vector in profile order (NaN = missing). Covariate correction is applied before. */
void jiga_judge_score(const jiga_profile_t *p, const float *x, jiga_judgement_t *out);
/* The final verdict for /status: never FAIL in OFF or SHADOW; a bad quality is never a product FAIL. */
bool jiga_judge_effective_pass(jiga_mode_t mode, bool jig_pass, const jiga_judgement_t *j);
#endif /* JIGA_JUDGE_H */
```

Storage for the full packed triangle at 48 features: 1,176 floats = 4.7 KB per profile [I].

**`jiga_fe.h`** (Prog side; UDP to the FE on the factory LAN):

```c
#ifndef JIGA_FE_H
#define JIGA_FE_H
#include <stdbool.h>
#include "jiga_judge.h"
#include "jiga_run.h"

bool jiga_fe_init(void);                         /* non-fatal; opens the UDP socket */
void jiga_fe_run_start(const char *run_id, const char *produto, jiga_test_t test, const char *model);
void jiga_fe_row(int64_t t_us, const jiga_out_t *out);   /* fire and forget, sequence numbered */
void jiga_fe_run_end(int64_t t_us, bool jig_pass, const char *reason);
/* Waits at most timeout_ms for the FE result; false on timeout (handled by the mode policy). */
bool jiga_fe_result(uint32_t timeout_ms, jiga_judgement_t *out);
bool jiga_fe_online(void);                       /* last heartbeat younger than 5 s */
#endif /* JIGA_FE_H */
```

**Integration in `jiga_link.c`** (pseudo-C; the lockstep loop gains only non-blocking calls; nothing waits inside it):

```c
static uint8_t s_trace_buf[40 * 1024];          /* static: allocated at link time, never in the run loop */
static jiga_trace_t s_trace;

static bool read_responses(jiga_parser_t *parser, runner_t *t)  /* existing function */
{
    /* ... existing read and parse ... */
    if (jiga_wire_parser_feed(parser, buf[i], &resp))
    {
        any = true;
        jiga_trace_frame(&s_trace, esp_timer_get_time(), &resp);  /* new: O(frame), no lock */
        if (t != NULL) { runner_on_response(t, &resp, now_ms()); }
    }
}

/* in run_test(), where the step change is already detected and logged: */
if (first || out.req.cmd1 != sent1 || out.req.cmd2 != sent2)
{
    int64_t t_us = esp_timer_get_time();
    jiga_trace_row(&s_trace, t_us, &out);   /* new */
    jiga_fe_row(t_us, &out);                /* new: UDP send with MSG_DONTWAIT, drops if the stack is busy */
}

/* in link_task(), after send_stop() and the bridge resume, before done(): */
jiga_trace_end(&s_trace, esp_timer_get_time(), pass, reason);
jiga_fe_run_end(esp_timer_get_time(), pass, reason);
jiga_judgement_t j = {0};
bool have = jiga_fe_result(FE_RESULT_TIMEOUT_MS, &j);  /* 2,000 ms; outside the UART session */
bool eff = jiga_judge_effective_pass(s_mode, pass, have ? &j : NULL);
if (pass && !eff) { snprintf(reason, sizeof(reason), "%s", j.reason); }
/* ... s_busy = false; done(eff, reason); existing order kept ... */
```

Points that keep existing behaviour intact [I]:

- The safe stop and the bridge resume still run first on every exit; the FE wait happens after the central is stopped and the UART is handed back.
- With mode `OFF` or `SHADOW`, or with no result, `eff == pass`: `/status` is byte-for-byte what it is today.
- `reason` keeps its 48-byte buffer; FE reasons are generated at most 47 characters long.
- `s_busy` is still cleared before `done()` [V `main/jiga_link.c`], so the Stinger can post the next run as soon as it sees the result. The FE wait adds up to 2 s to the visible run time only when the FE is late.

### 3.4 Task, core and priority plan

| Task | Core | Priority | Stack | Source | Notes |
|---|---|---|---|---|---|
| Wi-Fi driver | 0 (pinned) | 23 | IDF | [V `sdkconfig` `CONFIG_ESP_WIFI_TASK_PINNED_TO_CORE_0=y`] | |
| `esp_timer` | 0 | 22 | IDF | [V `CONFIG_ESP_TIMER_TASK_AFFINITY_CPU0=y`] | |
| lwIP `tcpip` | any | 18 | IDF | [V `CONFIG_LWIP_TCPIP_TASK_PRIO=18`] | |
| `jiga_link` | any | 12 | 4,096 | [V `main/jiga_link.c`] | Unchanged; the trace adds about 100 B of stack use [I] |
| `selector_port` tasks | any | 5 | 4,096 | [V `main/selector_port.c`] | |
| `selector_bridge` | any | 4 | 4,096 | [V `main/selector_bridge.c`] | |
| `ota_button_task`, `status_led_task`, httpd | any | 5 | 8,192 / 2,048 / IDF | [V `main/ota_button.c`, `main/main.c`] | |
| **new** `jiga_fe` receive task (Prog) | 1 | 6 | 3,072 | proposal | Blocks on `recvfrom`; parses FE heartbeats and results into a mailbox |
| **FE** `acc_drain` | 1 | 20 | 4,096 | proposal | Woken by the INT1 GPIO ISR (task notification); SPI bus initialized from this core, because the SPI ISR runs on the core that called `spi_bus_initialize()` [E S27] |
| **FE** `dsp` | 1 | 10 | 8,192 | proposal | Welch, zoom and envelope paths on ring buffers |
| **FE** `uart_tap` | 0 | 15 | 3,072 | proposal | Decodes the sniffed jig link with `jiga_wire`, emits row events |
| **FE** `net` | 0 | 8 | 6,144 | proposal | Record upload to the collector, result to the Prog |

### 3.5 Capture state machine, synchronized to the jig phases

```
            run_start (UDP from Prog, or first sniffed request)
   IDLE ------------------------------------------------------> ARMED
    ^                                                             | self-test, WHO_AM_I, gravity vector,
    |                                                             | clamp pressure, tap test (motor off)
    |        any gate fails ------------------------------------> | -> QUALITY = MOUNT/SELFTEST, keep logging
    |                                                             v
    |                                  first REST/ready window  BASELINE (ambient RMS, noise floor)
    |                                                             |
    |              row event (command change)                     v
    |      +--------------------------------------------------- CAPTURING: one open segment at a time
    |      |  close segment k: compute features (transient part,  |  FIFO overrun, clip, encoder loss
    |      |  steady part), append to the record                  |  -> mark the segment invalid
    |      +----------------------------------------------------->|
    |                                                             | run_end (UDP) or 5 s link silence
    |                                                             v
    +-------------------- REPORTED <----------------------- FINALIZING: run features, gates, score,
          record queued for upload; result sent to the Prog         record END block, SHA-256
```

Segment rules [I]:

- A segment starts at the time the first request with a new command was written (Prog timestamp, or the FE's own timestamp of the sniffed request) and ends at the next command change. Two consecutive rows with the same command (Pop MOTOR_ON 1000 U + 1000 U) form one 10 s segment; the row index is kept for alignment with the jig checks.
- Each motion segment is split into a transient part (from the command to steady speed, detected from the encoder when present, otherwise a fixed 1.0 s for single-phase and the first 0.5 s for Triflex rows) and a steady part. Spectral features use the steady part only; start-up time, peak current, jerk and impacts use the transient part.
- The reversal event on Pop tables (forward, about 150 ms off, reverse) is its own short segment: peak current, impact energy and dead angle are measured there.
- OFF segments after a motor segment give coast-down: `tau_coast_s` and `stop_counts`. SP's 10 s OFF rows are long enough for a full coast-down [V `main/jiga_pop.c`].
- REST, CONFIG and the Triflex ready phase are the ambient windows.

Timeline per test at the nominal 5 ms per U (J6; every value scales with the calibration):

| Test | Steady motion windows per run | Transient events per run | Ambient windows | Total |
|---|---|---|---|---|
| Legero, Híbrida/Axis | 3 x (10 s FWD + 10 s REV) = 60 s | 3 starts, 3 reversals, 3 stops | CONFIG rows 0.5 s, short RESTs (about 0.05 s) | about 63 s |
| SP | 3 x (10 s FWD + 10 s REV) = 60 s | 3 starts, 3 reverse starts, 6 coast-downs of 10 s | 3 x (0.5 + 5 + 5) s REST | about 152 s |
| Full Range (set 10) | Per cycle about 1.27 s each of FWD, FWD_FAST, REV, REV_FAST, REV (plus any window wait) | Speed changes at every row | 2 s ready, STOP rows 1.27 s | about 29 s minimum |
| Connect, Facility (set 20) | As above with the mirrored commands | As above | 2 s ready, 3 STOP rows per cycle | about 29 s minimum |

Notes [I]: the Pop baseline windows inside the sequence are short (CONFIG 0.5 s); a dedicated 2 s motor-off capture before `/iniciar` is accepted, or a longer first REST, would improve the ambient estimate, but changing the test tables changes the jig behaviour and needs the user's approval. The FE can instead record ambient between runs (the station is idle while the operator loads the next unit).

### 3.6 Ring buffers, DMA, timestamps and synchronization

Clock model [I]:

- Every FE channel is stamped against one clock, `esp_timer_get_time()` (µs, 64-bit) on the FE. Sensor sample clocks (IIS3DWB internal oscillator, I2S ADC crystal, PDM clock) drift against it, so each channel keeps a linear map `t_us = a + b · sample_index`.
- IIS3DWB: the INT1 watermark ISR stamps `t_isr` (IRAM handler, latency a few µs) and the drain task reads how many words were in the FIFO; the 256th sample entered the FIFO at about `t_isr` minus the ISR latency. A least-squares fit over the watermark events of a run (about 6,500 in 63 s) estimates `b`, the real ODR, to well below 0.1 %. That real ODR (`fs_hz` in `jiga_feat_cfg_t`) scales every frequency; using the nominal 26,667 Hz would smear the zoom spectrum [I].
- PCNT: a 2 kHz `gptimer` ISR latches `(t_us, count)` pairs into a ring; the speed at any accelerometer sample time is interpolated from them.
- Jig link: the FE sniffs both directions of UART2 through an isolator and stamps each completed frame; the Prog's own trace stamps requests and responses with the Prog clock. The two traces are aligned offline by matching frame sequences, which needs no shared clock [I].
- Cross-device alignment (Prog to FE) for row boundaries only needs about 10 ms; the sniffed requests give that directly. A hardware sync wire is not needed [I].
- Wall clock: add SNTP to both (`esp_netif_sntp_init()`; the IDF default update period is one hour [E S29]); records carry UTC plus a `time_synced` flag, and intra-run math uses the monotonic clock only.

Buffers on the FE (ESP32-S3, internal SRAM unless marked) [I]:

| Buffer | Size | Notes |
|---|---|---|
| IIS3DWB DMA read buffers | 2 x 256 words x 7 B = 3.5 KB | Ping-pong; DMA-capable internal RAM |
| Accelerometer sample rings, int16, 3 axes | 3 x 4,096 x 2 B = 24 KB | 154 ms of history for the 50 % overlap Welch frames |
| Raw run capture, int16, 3 axes (Phase 1 only) | 160 KB/s; a 63 s Legero run = 10.1 MB | PSRAM 8 MB holds about 50 s; stream to the SD card in 64 KB chunks instead, or keep 2 axes |
| PCNT latch ring | 2,000 x 12 B = 24 KB per second, ring of 2 s = 48 KB | PSRAM acceptable |
| I2S ADC (V, I) DMA | 4 x 1,024 x 8 B = 32 KB | 48 kSPS stereo, 32-bit slots |
| Microphone DMA | 4 x 1,024 x 4 B = 16 KB | |
| DSP work (shared FFT buffer, window, twiddles) | about 32 KB | Reused sequentially by all channels |
| Record under construction | 64 to 256 KB | PSRAM; features, PSD summaries, traces |

On the Prog (option B) the only new buffers are the 40 KB trace and a 2 KB FE mailbox; in option A the trimmed in-Prog pipeline needs about 60 KB (int16 rings, one shared 1,024-point float FFT, no microphone, no raw capture) [I].

### 3.7 Feature extraction

Signal paths per accelerometer axis [I]:

1. **Wide band**: Hann window, 2,048-point real FFT (computed as a 1,024-point complex FFT plus the real-split step), 50 % overlap, at about 26.7 kHz: Δf = 13.0 Hz, about 26 frames/s. Welch-average per steady segment. Outputs: 1/3-octave band levels (Siemens notes third-octave bands, orders and envelope separated faulty units where overall levels did not [P R2 S13]), spectral centroid, flatness, high-band energy for bearings and impacts.
2. **Zoom low band**: low-pass and decimate by 16 (a two-stage FIR), 1,667 Hz, then a 2,048-point real FFT: Δf = 0.81 Hz over 0 to 800 Hz, frames every 0.6 s with 50 % overlap. Outputs: 1x, 2x and higher shaft orders at the measured f_r, 2x and 4x line (120, 240 Hz at 60 Hz), and the 116 Hz versus 120 Hz separation on Legero.
3. **Envelope**: band-pass on the mount's usable band (from the tap test, for example 1.5 to 4 kHz), rectify, low-pass at 400 Hz, decimate to 1,667 Hz, 2,048-point FFT. Outputs: envelope levels at shaft orders and at bearing orders once the geometry is known [Q11].
4. **Time domain**, streaming: mean (gravity, orientation check), RMS, positive and negative peak, crest factor, skewness, kurtosis, impact count (samples above k times the running RMS with a dead time), jerk RMS (first difference).

Formulas used [I, standard definitions]:

- RMS = sqrt(m2), with mean removed; crest = max|x| / RMS; kurtosis = m4 / m2²; skewness = m3 / m2^1.5, computed from streaming raw sums `s1..s4` in double precision to avoid cancellation.
- Band level: L_b = 10 log10(Σ_{k in b} PSD_k · Δf) in dB re 1 g²; order level: the same over k·f_r ± 2 bins, with f_r measured per frame.
- Coast-down: fit ω(t) = ω0 · exp(-t / τ) on the 90 % to 10 % part of an OFF segment by linear regression of ln ω; τ falls when drag rises (lubrication, rubbing).
- Speed ripple order spectrum: resample the 2 kHz speed trace to equal angle steps using the cumulative count, then FFT over whole revolutions; k-th order amplitude in % of mean speed.
- DUT count ratio: DUT counts per jig-encoder revolution over each motion segment; its spread on golden units sets the limit for encoder and slip faults.
- Reversal dead angle: angle the jig encoder on the output stays still after the motor-side reference reverses (needs two encoders that straddle the gear train).
- Current: Irms and Vrms per mains cycle; P = mean(v·i); PF = P / (Vrms·Irms); THD and h3 to h9 from a 1 s FFT of i; sidebands at f_line ± k·f_r with f_r from the encoder or the zoom spectrum.

Order tracking choice [I]: full computed order tracking (angle-domain resampling of the 26.7 kHz stream) is reserved for the FE with PSRAM or for offline work. On the steady part of single-phase rows the speed changes little, so frequency bands placed at the measured mean speed per frame are enough. On inverter rows it is the reverse: use the encoder speed per frame, and drop frames whose speed varies by more than about 2 %.

ESP-DSP functions [E S30]: `dsps_fft4r_fc32` / `dsps_fft2r_fc32` with the real-split step, `dsps_wind_hann_f32`, `dsps_biquad_f32` for band-pass and low-pass, `dsps_fird_f32` for decimation, `dsps_dotprod_f32` for band sums, `dspm_mult_f32` for the Mahalanobis step. Float on the ESP32 (its float FFT is twice as fast as its int16 FFT); on the S3 the int16 FFT is about 6 times faster than float (15,623 vs 97,847 cycles for 1,024 points), so the S3 FE can use `dsps_fft2r_sc16` for the wide-band path if CPU ever matters [E S30].

### 3.8 Memory and CPU budgets

CPU per second of capture, from the official cycle counts [E S30] and the rates above (ESP32 at 160 MHz = 160 M cycles/s; the S3 needs the same or fewer cycles and runs at up to 240 MHz) [I arithmetic]:

| Work | Cycles per second | Share of one ESP32 core at 160 MHz |
|---|---|---|
| FIFO parse, int16 to float, 3 axes x 26.7 k samples | about 1.1 M | 0.7 % |
| Wide-band Welch: 3 axes x 26 frames x (75 k FFT + 25 k window, split, magnitude, band sums) | about 7.8 M | 4.9 % |
| Decimation to 1,667 Hz, 3 axes | about 1.6 M | 1.0 % |
| Zoom FFTs, about 5 per s in total | about 0.5 M | 0.3 % |
| Envelope path, one axis (4 biquads at 17 cycles per sample, plus FFT) | about 2.1 M | 1.3 % |
| Streaming moments and impacts, 3 axes | about 1.2 M | 0.8 % |
| Encoder latch ISR at 2 kHz plus speed math | about 0.6 M | 0.4 % |
| Current: 2 channels at 48 kSPS, per-cycle RMS and power, one 4,096-point FFT per second | about 2.5 M | 1.6 % |
| Microphone: 48 kSPS Welch, 2,048-point | about 4.7 M | 2.9 % |
| **Total** | **about 22 M** | **about 14 %** |

Memory (FE): about 180 KB of internal SRAM for buffers and DSP plus PSRAM for raw capture and records (section 3.6); the N16R8 carries 16 MB flash and 8 MB octal PSRAM [E S31], and the S3 chip has 512 KB of internal SRAM (Espressif chip datasheet, not re-checked in this pass [I]). Flash: ESP-DSP plus feature code about 60 to 120 KB [I]; trivial against 16 MB.

### 3.9 Verdict and the Stinger contract (`/iniciar`, `/status`)

Contract today [V `docs/stinger-api-iniciar-status.md`]: `/status` returns `{"id","status","message"}`; status 0 idle, 1 running, 2 success, 3 error; `message` is always an array, empty when there is no error; unknown input fields in `/iniciar` are ignored; the body is at most 1,024 bytes; the Prog keeps at most 4 messages of 160 characters [V `main/preset_server.c` `PRESET_MAX_MSGS`, `PRESET_MSG_LEN`]. A jig run is selected by an empty `caminho` [V same doc and `main/preset_server.c`].

| Mode | `/status` on a jig PASS | `/status` on a jig FAIL | FE quality bad or FE offline | Who sees the motion result |
|---|---|---|---|---|
| OFF | Unchanged | Unchanged | n/a | Nobody |
| **SHADOW** (Phase 1 to 2) | Unchanged: status 2, empty `message` | Unchanged | Unchanged | Record and admin endpoint only |
| ASSIST (Phase 3) | Status 2; one advisory note in `message` only if the Stinger team agrees that a note on a PASS is safe (precedent: the unlisted-produto note on a run that proceeds [V `docs/jiga-architecture.md` 3.3]) [Q9] | Unchanged | Unchanged | Operator via the Stinger UI or the selector LCD |
| ENFORCE (Phase 4, per validated fault class) | Status 3 with `jig test failed: <motion reason>` when the score fails | Unchanged (the jig reason wins) | Policy per artifact: fall back to the jig verdict with a note, or refuse with `motion sensing unavailable` [Q9] | Everyone |

Input side, backward compatible: optional new `/iniciar` fields such as `serie` (unit serial), `operador` (operator badge, pseudonymized), `posto` (station) are ignored by today's firmware and stored by the new one [I; rule "unknown fields are ignored" V]. The Stinger `id` is the join key between Prog, FE and collector records.

Output side: do not add fields to `/status` while the ADVPL parser's tolerance is unknown (R1 O10, still open) [Q9]. Detail goes to new read-only endpoints.

Reason texts (47 characters maximum, ASCII, stable wording for statistics) [I]: `motion: vibration high (fwd, cycle 2)`, `motion: hum at 2x line (fwd)`, `motion: knocks at reversal`, `motion: slow start (1.9 s)`, `motion: start current high`, `motion: encoder count mismatch`, `motion: output slip`, `motion: no movement detected`, `measurement invalid: sensor mount`.

### 3.10 New admin endpoints

All under the existing admin authentication [V `main/admin_api.c` `preset_server_basic_auth_ok()`], registered with `http_log_register()`, JSON with `Content-Length`, ASCII; state-changing ones need the `X-Admin` header and are refused with 409 during a run, like the existing ones [V `main/admin_api.c` `claim()`].

| Method and path | Phase | Purpose | Response |
|---|---|---|---|
| `GET /admin/jiga/trace?seq=<n>` | 0b | DUT frame trace of run `n` (default last) | `application/octet-stream`, the `PJTR` buffer; 404 if overwritten |
| `GET /admin/jiga/fe` | 1 | FE status: online, firmware, sensors, last gates, last result | JSON |
| `GET /admin/jiga/result?seq=<n>` | 1 | Motion judgement of run `n`: mode, quality, score, top features, record hash | JSON |
| `GET /admin/jiga/artifact` | 2 | Active and standby artifact: id, version, SHA-256, signature status, mode | JSON |
| `POST /admin/jiga/artifact` | 2 | Upload a signed profile or model artifact to the standby slot | 200 / 400 bad signature / 409 run active |
| `POST /admin/jiga/artifact/activate` | 2 | Switch slots (rollback = activate the other slot) | 200 / 409 |

`preset_server.c` sets `max_uri_handlers = 16` with 15 used (7 plus 8 admin) [V `main/preset_server.c` line 1926 comment], and `http_log.c` wraps at most `HTTP_LOG_MAX_URIS = 24` [V `main/http_log.c` line 19]; six new URIs need `max_uri_handlers` raised to at least 21, and both limits kept consistent [I].

### 3.11 NVS, partitions, OTA and the boot sequence (impact on fielded units flagged)

| Item | Design | Fielded-unit impact |
|---|---|---|
| NVS keys | **None** in Phases 0 to 3: mode, thresholds and the FE address live in the signed artifact or come from the FE's announcements (UDP broadcast) | None |
| `NVS_SCHEMA_VERSION` | Stays 1 [V `main/nvs_schema.h`] | None. **FLAG:** if a later phase adds a namespace (for example `jiga_fe` with `ip`, `port`), decide with the user whether that counts as a layout change. `nvs_schema_check()` only compares the version key and erases all of NVS on a mismatch [V `main/nvs_schema.c`], so a bump wipes Wi-Fi credentials, the Ethernet static IP and boot counters on every unit at upgrade |
| `partitions.csv` | **Unchanged**. The 192 KB `spiffs` data partition at 0x3D0000 is unused today (only a comment mentions SPIFFS [V `main/preset_server.c` line 1499; no `esp_vfs_spiffs_register` in `main/`]); `jiga_store` uses it raw through `esp_partition_*`: two 64 KB artifact slots plus a 64 KB ring of compact run summaries | None. **FLAG:** resizing it or adding a `model` partition changes `partitions.csv`; OTA cannot rewrite the partition table, so every fielded unit would need a serial reflash. Avoid on this hardware |
| OTA image | About +30 to 60 KB for option B, +100 KB for option A, against 974 KB free in the slot [V `build/prog_wifi.bin` size; I estimate] | None; same `esp_encrypted_img` path [V `main/ota_button.c`] |
| `HW_VERSION` | Unchanged for firmware-only phases [V `main/device_info.h` `HW_VERSION 2`]; a Prog PCB respin for option A or the S3 gets a new value | None for B. The manifest `hw` check is skipped when the field is missing (warning only) [V `main/ota_button.c`], so every manifest must carry `hw` once two boards exist |
| Boot sequence | Add `jiga_fe_init()` after `selector_bridge_start()` and before the app is marked valid; non-fatal (no `ESP_ERROR_CHECK`); an FE that is offline never blocks validation | None. Keeps the rule that validation depends only on the HTTP server [V `main/main.c`] |
| GPIO ISR service (option A only) | `ethernet_init()` calls `ESP_ERROR_CHECK(gpio_install_isr_service(0))` [V `main/ethernet_manager.c`]; any sensor code that installs it must run after `ethernet_init()` and accept `ESP_ERR_INVALID_STATE`, or enabling Ethernet would abort at boot | n/a for B |

### 3.12 Failure and safe modes

| Failure | Detection | Behaviour |
|---|---|---|
| FE offline or late | No heartbeat for 5 s; no result within 2 s after the run | Shadow and assist: `/status` unchanged, result `quality = TIMEOUT` in the record. Enforce: policy from the artifact |
| Sensor missing, self-test fail | `WHO_AM_I`, self-test | Run continues; motion quality `NO_SENSOR` / `SELFTEST`; never a product FAIL |
| Bad mount | Gravity vector, tap response, clamp pressure | One automatic re-clamp request, then `quality = MOUNT` |
| FIFO overrun, clipping, encoder loss | Status flags, counters | Segment marked invalid; run invalid if a required segment is invalid |
| Mains out of range | Vrms, frequency | `quality = SUPPLY` |
| Trace buffer full | `dropped` counter | Logging stops; the jig run is unaffected |
| Bad artifact | Signature or CRC fails | Upload refused; the active slot stays in force |
| Any motion-path error | Code paths return errors | The jig run, the safe stop and the bridge handover are never delayed or skipped [V current order in `main/jiga_link.c`] |
| Mechanical | Encoder speed not zero | The FE keeps the clamp and coupler locked until zero speed (NR-12 interlock [E S39]) |

### 3.13 Shadow mode as the first rollout step

Shadow mode runs the whole chain (capture, features, gates, score) and stores results, but `jiga_judge_effective_pass()` returns the jig verdict unchanged. Entry: the FE passes bench tests. Exit to assist: Phase 2 metrics met (section 8). In shadow mode the operator's PASS/FAIL is the label; the system's opinion is never shown to the operator during the labelling period, to keep the labels blind [I].

### 3.14 Message and record formats

Prog ↔ FE messages: UDP on the factory LAN, one JSON object per datagram (under 512 bytes, ASCII), sequence-numbered, sent twice 20 ms apart for the run boundaries; the FE also sniffs the link, so a lost row event is recovered from the wire [I].

```json
{"t":"run_start","v":1,"seq":101,"prog":"02:AB:CD:EF:01:23","run":"1234","run_uuid":"5f0c9a1e7d3b4c21a8e0f6b2c4d6e8f0",
 "produto":"F02303100","test":"legero","model":"LEGERO_V2","popup":"AGILITY LEGERO V2.5","fw":"1.0.0","ms_per_u":5,"mono_us":81234567}
{"t":"row","v":1,"seq":102,"run_uuid":"5f0c...e8f0","mono_us":81734567,"cycle":0,"row":2,"phase":"cycle","cmd1":1,"cmd2":1,"moving":true}
{"t":"run_end","v":1,"seq":140,"run_uuid":"5f0c...e8f0","mono_us":144901234,"jig_pass":true,"reason":""}
{"t":"result","v":1,"seq":9001,"run_uuid":"5f0c...e8f0","mode":"shadow","quality":"ok","verdict":"pass","d2":7.9,"d2_limit":31.4,
 "top":[["acc_r_fwd_line2x_db",2.1],["cur_fwd_pf",-1.4],["acc_r_rev_kurt",1.2]],"reason":"","artifact":"legero-dz-2027.01.3"}
{"t":"hb","v":1,"seq":9002,"fe":"FE-07","fw":"0.4.2","sensors":"acc,acc_ref,mic,vi,enc","state":"idle"}
```

Run record: binary TLV file `PJR1` (header, blocks with per-block CRC32, an END block with the total length and CRC32 of the file; the collector adds a SHA-256 on receipt), layout in Appendix C.1. Metadata travels as a JSON block inside the record (Appendix C.2). Large raw blocks (`ACC_RAW`, `MIC_RAW`, `CUR_RAW`, `ENC_TRACE`) are optional and chunked at 64 KB so an upload can resume.

### 3.15 Test plan

Host tests (same toolchain as today: `zig cc` from the IDF Python venv, `-std=c11 -Wall -Wextra -Werror`, both values of `JIGA_PRODUTO_CHECK_ENABLED` [V `tests/run_host_tests.ps1`]). New `.c` files go into the script's `$srcs` and the pure-C ones also into `main/CMakeLists.txt` `SRCS` [V].

| Suite | Cases |
|---|---|
| Existing `test_jiga.c` (452 checks [V `docs/jiga-architecture.md`]) | Must pass unchanged after the `jiga_out_t` extension; add checks that `phase`, `row` and `moving` follow every table row of Legero, Híbrida/Axis, SP, set 10 and set 20 |
| `test_seg()` | Command-to-kind map for every row of every test; two equal consecutive commands give one segment; set 20 mirrored kinds |
| `test_trace()` | Encode then decode 10,000 synthetic frames of both families; byte-exact round trip; dt escape above 255 ms; buffer-full sets `dropped` and keeps the buffer decodable; row events interleaved |
| `test_rec()` | Block CRCs, END block, truncated file detection, unknown block types skipped by the decoder |
| `test_feat()` | Sine of amplitude A: RMS = A/√2 within 0.1 %, crest √2, kurtosis 1.5; seeded Gaussian noise: kurtosis 3 ± 0.1; impulse train: crest and impact count; 120 Hz tone lands in the 2x-line band; 116 Hz and 120 Hz tones resolved in the zoom path; 3 kHz carrier amplitude-modulated at 87 Hz gives an envelope peak at 87 Hz; synthetic speed trace gives the set rise time and τ within 2 % |
| `test_judge()` | Mahalanobis distance against a hand-computed 3-feature case; NaN handling; reasons under 48 bytes; `effective_pass` never fails a unit in OFF or SHADOW or on bad quality |

Bench tests [H]:

1. FE bring-up: `WHO_AM_I`, self-test, watermark rate 104 Hz, zero overruns over 30 minutes with Wi-Fi or Ethernet traffic and an SD write load.
2. Jig timing regression on the Prog: Saleae on UART2, request period and response latency histograms with and without the trace and UDP events; acceptance: median shift below 1 ms and no gap above `RETX_MS` (100 ms).
3. Sensor chain: reference shaker on each sensor block; tap-test repeatability over 50 re-mounts per operator type.
4. Coupler error budget (section 2.3) on a reference motor.
5. Soak: 1,000 consecutive runs; heap minimum from `GET /info` stays flat; every record decodes and matches its CRC.

Hardware in the loop [I]: a DUT simulator speaking the jig protocol on UART (a PC or spare board emulating the central's replies, including the ignored bytes), plus a motor test stand (one golden motor-gearbox per operator type, driven by a known-good central) for thousands of cycles and seeded-fault sessions.

---

## 4. ESP32-S3-WROOM-1 (N16R8) upgrade, framed for the jig side

### 4.1 Summary

Two different uses of the S3 are possible: (a) replace the ESP32-WROOM-32D on the Prog (the jig controller), or (b) use the S3 as the MCU of the jig-side sensor front end. Use (b) gains everything the sensors need (PSRAM for raw capture, SIMD for FFTs, two I2S, pins) without touching the Prog, its OTA images or fielded units. Use (a) is feasible but buys nothing this plan needs.

S3 facts used [E S25, S31]: 45 GPIOs (GPIO0 to GPIO21 and GPIO26 to GPIO48); strapping pins GPIO0, 3, 45, 46; GPIO26 to 32 serve the SPI flash and PSRAM; on octal-PSRAM modules GPIO33 to 37 are also taken; GPIO19 and 20 are USB-JTAG by default. N16R8 = 16 MB quad SPI flash and 8 MB octal SPI PSRAM, rated -40 to 65 °C ambient [E S31] (lower than the 85 °C variants; check the jig enclosure temperature [H]).

### 4.2 Pin-by-pin compatibility of every GPIO used today

| ESP32 GPIO | Function today | On the S3-WROOM-1 N16R8 | Proposed S3 pin | Action |
|---|---|---|---|---|
| 0 | Boot switch | Strapping, same boot role | 0 | Keep |
| 1 / 3 | UART0 console TX / RX | GPIO3 is a strapping pin; S3 UART0 defaults to GPIO43 / GPIO44 | 43 / 44 | Move the programming header |
| 4 | ENC28J60 INT | Normal | 9 | Moved only to group the Ethernet pins (4 would also work) |
| 5 | ENC28J60 CS (strapping on ESP32) | Normal on S3 | 10 | Move (SPI2 IO_MUX CS0) |
| 16 / 17 | UART2 RX / TX (central) | Normal | 16 / 17 | Keep |
| 18 | ENC28J60 SCLK | Normal | 12 | Move (SPI2 IO_MUX CLK) |
| 19 | ENC28J60 MISO | USB D- by default | 13 | Move (SPI2 IO_MUX Q) |
| 21 | ENC28J60 RESET (probable) | Normal | 21 | Keep |
| 23 | ENC28J60 MOSI | Does not exist | 11 | Move (SPI2 IO_MUX D) |
| 25 | UART1 TX (selector) | Does not exist | 5 | Move |
| 26 | UART1 RX (selector) | Flash/PSRAM line | 6 | Move |
| 32 | ETH LED | Flash/PSRAM line | 47 | Move (3.3 V on N16R8; on 1.8 V-flash variants GPIO47/48 follow 1.8 V [H]) |
| 33 | Wi-Fi LED | Octal PSRAM line | 48 | Move |
| 34 | PROG / OTA button (input only) | Octal PSRAM line | 38 | Move; internal pull-up available, keep the external one |

Result [I, count from the table]: 7 functions must move because their pin is missing or taken on the N16R8 (MOSI 23, UART1 TX 25, UART1 RX 26, ETH LED 32, Wi-Fi LED 33, button 34) or is USB by default (MISO 19). The console moves to the S3's default UART0 pins 43/44. The other moves in the table only group the Ethernet signals on the SPI2 IO_MUX pins and are optional. The WROOM-32D and the WROOM-1 do not share a pad map, so the PCB must be redrawn [I].

Usable S3 pins with USB-JTAG kept: 1, 2, 4 to 18, 21, 38 to 42, 47, 48 (25 pins) plus the console pair 43/44 [I from E S25]. Option A on the S3 (sensors on the Prog) needs about 33 signals: Ethernet 6, two UARTs 4, console 2, LEDs and button 3, IIS3DWB 5, two encoders 4, stereo ADC 3, microphone 2, I2C 2, tapper and fixture inputs 2. It fits only with an I2C I/O expander for LEDs, button and fixture switches, another argument for option B.

### 4.3 Firmware port items for the Prog on the S3

| Item | Finding | Work |
|---|---|---|
| IDF target | `sdkconfig.defaults.esp32s3` exists but sets only the target and BT flags [V]; `dependencies.lock` records `target: esp32` [V] | `idf.py set-target esp32s3` through `scripts\build.ps1`; extend the S3 defaults: 16 MB flash, octal PSRAM at 80 MHz, CPU 240 MHz, console on UART0 43/44 or USB-Serial-JTAG, BT disabled (no BT API is used [V grep]) |
| SPI DMA channel | `spi_bus_initialize(CONFIG_EXAMPLE_ENC28J60_SPI_HOST, &buscfg, 1)` [V `main/ethernet_manager.c`]; on GDMA chips the IDF accepts only `SPI_DMA_DISABLED` or `SPI_DMA_CH_AUTO` and returns `ESP_ERR_INVALID_ARG` ("chip only support spi dma channel auto-alloc") [V IDF `spi_common.c`, `SOC_GDMA_SUPPORTED` branch]; `ESP_ERROR_CHECK` would abort, and repeated panics would trip the boot-loop NVS erase [V `main/nvs_schema.c`] | Use `SPI_DMA_CH_AUTO` (valid on the ESP32 too) |
| SPI host | Host id 2 is `SPI3_HOST` [V `hal/spi_types.h`]; it exists on the S3 | Keep, or move to `SPI2_HOST` to use the IO_MUX pins of section 4.2 |
| Vendored ENC28J60 | Generic `spi_device_*` and GPIO-interrupt code, no target-specific branches (no `CONFIG_IDF_TARGET` in the driver [V grep]); DMA buffers come from `heap_caps_malloc(..., MALLOC_CAP_DMA)` (internal RAM on the S3) [V `esp_eth_mac_enc28j60.c` line 805]; its CMake already picks dependencies by IDF version [V `components/enc28j60/CMakeLists.txt`] | Build and bench test only; keep the three local patches untouched [V `.kiro/steering/enc28j60-vendored.md`] |
| Pins | Defines in `ethernet_manager.c`, `selector_bridge.c`, `main.c`, `ota_button.c`; the LED pins are duplicated (`MQTT_LED_PIN` 32 in `ota_button.c`) [V] | One `board_pins.h` selected by `HW_VERSION` |
| Partitions | New file for 16 MB, for example: nvs 64 KB, otadata, two 4 MB OTA slots, 4 MB data partition for records and models, 64 KB coredump | Selected by target in the build; the ESP32 `partitions.csv` stays untouched |
| OTA and image format | `esp_encrypted_img` 2.7.1 documents the S3 (DS-peripheral option for S2/S3/C3) [E S32]; images are per chip, and the manifest `hw` field guards against cross-flashing [V `main/ota_button.c`] | New `HW_VERSION` (3), separate manifest and encrypted image per board |
| Managed components | One managed dependency plus its transitive one [V `main/idf_component.yml`, `dependencies.lock`] | Re-resolve for the new target |
| Wi-Fi and Ethernet parity | Both interfaces must work for every network feature [V `.kiro/steering/tech.md`]; Ethernet is compiled out today (`ETHERNET_ENABLED 0`) [V] | Bench: DHCP, static IP, throughput, TX-stuck recovery (patch 0003) on the S3 |
| NVS | New hardware starts empty; `NVS_SCHEMA_VERSION` stays 1 | None |
| Selector bridge and jig link | 9,600-baud timing, panel reply gate | Bench with a real central and selector |

### 4.4 PCB respin items (Prog option A or S3)

New module footprint and keep-out for the PCB antenna; 3.3 V regulator sized for the S3's Wi-Fi peaks; USB connector (native USB-Serial-JTAG) or the UART0 header on 43/44; strapping resistors for GPIO0/3/45/46; sensor connector with ESD protection if option A; level shifting for any 5 V or 12 V inputs; reroute both UARTs, Ethernet SPI, LEDs and button; a new board revision marking and `HW_VERSION`. Details of the current routing must be read from the design files (only partial text is extractable from the V1.3 PDF) [H].

### 4.5 Effort estimate (engineer-days)

| Work | Prog on the S3 (use a) | S3 as the FE (use b) |
|---|---|---|
| Target, sdkconfig, partitions, `board_pins.h`, DMA fix | 2 to 3 | 1 to 2 (new project) |
| OTA, `HW_VERSION`, manifests, encrypted images | 1 | 1 |
| Ethernet bring-up on the S3 (ENC28J60 or W5500-class for the FE) | 1 to 2 | 1 to 2 |
| Bridge, jig link and Wi-Fi regression on the bench | 2 to 3 | n/a (the Prog is unchanged) |
| Full regression (OTA, rollback, boot loop, admin API, log server) | 2 to 4 | 1 |
| Sensor drivers and DSP pipeline | 0 (or 10 to 15 for option A) | 10 to 15 |
| **Firmware subtotal** | **8 to 13** (plus 10 to 15 for sensors in option A) | **14 to 21** |
| Schematic, layout, review | 6 to 9 | 6 to 9 |
| Fabrication and assembly (calendar) | 2 to 4 weeks | 2 to 4 weeks |
| Bring-up | 2 to 3 | 2 to 3 |

### 4.6 Which features need the S3

| Feature | ESP32-WROOM-32D (Prog today) | S3 needed? |
|---|---|---|
| DUT frame trace, row events, result relay | Yes, about 42 KB RAM | No |
| Feature-based scoring (Mahalanobis on up to 48 features) | Yes, microseconds per run [I] | No |
| Full sensor set wired to the jig controller | No: pins | S3 helps but still needs an I/O expander |
| Raw 3-axis capture of a whole run on the device | No (10 MB per Legero run) | PSRAM holds about 50 s; SD card still needed |
| Computed order tracking at 26.7 kHz, envelope and microphone together | Possible but tight in RAM | Comfortable |
| Small neural models (autoencoder, 1D CNN) on raw spectra | Small dense models only | ESP-NN assembly kernels on the S3; ESP-DL targets the S3 [E S33, S35] |

### 4.7 Alternative: an external sensor front-end board with its own MCU

| Aspect | Design |
|---|---|
| MCU | ESP32-S3-WROOM-1 N16R8 (same toolchain and IDF version as the Prog; reuses the pure-C modules). Alternatives: STM32 or RP2040 class with an Ethernet PHY; cheaper per board but a second toolchain [I] |
| Inputs | SPI2 accelerometer plus base-plate reference, I2S0 PDM microphone, I2S1 24-bit stereo ADC (V, I), PCNT jig encoder and DUT tap, two UART RX taps of the jig link through a digital isolator, I2C T/RH and IR temperature, clamp pressure (analog), fixture switches, tapper output |
| Storage | microSD (SDMMC 4-bit) as a store-and-forward buffer of raw blocks; the 16 MB flash holds artifacts |
| Network | Wired Ethernet preferred for raw uploads; Wi-Fi acceptable for features only |
| Link to the Prog | UDP events and results (section 3.14); no new Prog pins; the sniffed UART gives the row timing even if UDP is lost |
| Power | From the jig's 24 V or 5 V supply, isolated from the DUT's mains side |
| Updates | Its own OTA with its own `hw` identifier and signed or encrypted images, following the Prog's OTA pattern |
| Cost class | Electronics BOM of the order of USD 50 to 150 without sensors; sensors USD 10 to 300 each; the fixture mechanics (clamp, nest, coupler, guards) dominate at USD 500 to 3,000 per station [I, order of magnitude; get quotes] |

### 4.8 Verdict

- **Do not port the Prog to the S3 for this feature.** It is feasible (section 4.2 maps every pin, section 4.3 lists every change, 8 to 13 engineer-days plus a respin), but nothing here requires it, and it adds a second hardware revision to the field.
- **Use the S3 N16R8 as the jig-side front-end MCU** if Phase 1 confirms the value: it gives PSRAM, SIMD and pins where the sensors are, keeps sensor cables short, and leaves the Prog, its OTA images and its NVS untouched.
- Reconsider an S3 Prog only if the Prog board is respun for other reasons and the jig and FE are to be merged into one board.

---

## 5. Data collection on the assembly line

### 5.1 Capture protocol per run

| Step | Operator | System (FE and Prog) | Checks |
|---|---|---|---|
| 1. Load | Places the unit in the locating nest | FE: idle ambient capture between runs | Nest sensor: unit present |
| 2. Clamp | Two-hand start or light curtain closes the clamp | FE reads clamp pressure | Pressure at set point |
| 3. Couple | Engages the encoder coupler (or it engages with the clamp) | FE reads the coupler-engaged switch | Switch closed |
| 4. Identify | Scans the unit serial (barcode) | Stinger holds the serial and the operator; sends `/iniciar` with `id` (and the optional `serie`) | Serial format |
| 5. Pre-run | n/a | FE: sensor self-test, gravity vector, tap test, ambient RMS | Gates G1 to G5 (section 5.12) |
| 6. Run | Watches as today | Prog runs the jig test; FE captures per segment | G6 to G9 during the run |
| 7. Result | Records PASS/FAIL as today (shadow phases: blind to the system) | Prog reports `/status`; FE finalizes the record and queues the upload | Record CRC |
| 8. Release | Unclamps after the zero-speed interlock | FE releases the interlock at zero speed | Speed = 0 |

### 5.2 Record schema and metadata

Every run produces one record keyed by `run_uuid` (random 128-bit, made by the Prog at run start) and joined to the Stinger by `stinger_id`. Fields marked **R** are required for a record to enter the training set.

| Group | Field | Type | Source | R |
|---|---|---|---|---|
| Identity | `run_uuid`, `stinger_id` (number or string, as sent [V Stinger doc]), `seq` (Prog history sequence) | string, string, int | Prog | R |
| Unit | `serial`, `lot`, `build_date`, operator type (`DZ_STARK`, `BV_POTENZA`, ...), central family | strings | Stinger or `/iniciar` optional fields | R (serial) |
| Product | `produto`, `cliente`, `estado` | strings | `/iniciar` [V] | R (produto) |
| Test | `test` (`legero`, `sp`, ...), `model` (`LEGERO_V2`), raw `popup` text, `ms_per_u`, test-table version | strings, int | Prog [V `jiga_models_select()`] | R |
| Firmware | Prog version (`PROJECT_VER`, currently `1.0.0` [V `CMakeLists.txt`]), ELF SHA-256 from the app descriptor, `HW_VERSION`; FE version and board id; artifact id and SHA-256 | strings | Prog, FE | R |
| Sensors | Per sensor: kind, part, serial, range, `cal_id`, calibration date | list | FE | R |
| Fixture | `station`, `fixture_id`, `mount_id` (sensor block), `coupler_id`, cycle counts of each, clamp pressure, nest id | strings, ints, float | FE | R |
| Mount quality | Gravity vector (3 floats), tap response band levels and first resonance, pre-run ambient RMS, re-mount count in this run | floats | FE | R |
| People | `operator_pseudo_id` (salted hash), `shift` | strings | Stinger | R (shift) |
| Environment | Ambient temperature, RH, motor housing temperature at start and end, Vrms, mains frequency | floats | FE | R |
| Time | UTC start and end, `time_synced`, monotonic start (µs) on Prog and FE | strings, bool, int | Prog, FE | R |
| DUT link | `PJTR` trace (all accepted frames and row events), jig result and reason | binary, bool, string | Prog | R |
| Segments | kind, cycle, row, command, start and end (µs), valid flag | table | FE | R |
| Features | Per segment and channel (section 3.7), plus run-level aggregates | float arrays | FE | R |
| Raw | Optional chunks: accelerometer, microphone, V/I, encoder latch trace | binary | FE | No |
| Quality | Gate results G1 to G12 | table | FE | R |
| Verdict | Mode, score, limit, verdict, reason, top features | mixed | FE | R |
| Labels | Not in the device record: operator verdict, second inspection, teardown, seeded fault id, field return | separate table | Collector | n/a |

Labels live in a separate, append-only table with provenance (who, when, method, confidence); a record is never edited after upload [I].

### 5.3 Where data is stored and how it moves

```
FE (RAM, PSRAM) --> FE microSD ring (raw + records, about 30 days at Phase 1 rates)
     |                                   |
     +---- features, result (UDP) ----> Prog (result relay into /status in assist and enforce modes)
     |
     +---- HTTP PUT, chunked, resumable --> Collector service on the line PC or a server on the factory LAN
                                              |-- object store: raw blocks (Parquet or HDF5 after decode)
                                              |-- database: runs, features, labels, artifacts (PostgreSQL)
                                              +-- optional nightly sync to the company cloud (S3) by IT
Prog: trace ring in RAM (last run) and run summaries in the spiffs partition ring; served by admin endpoints
Stinger: keeps its own run result; joins by stinger_id
```

Choices [I]: the collector, not the Prog, holds any cloud credentials; the Prog keeps no secrets beyond what it has today. A Stinger endpoint for the data is possible later but ADVPL handling of binary blocks is a burden; the Stinger only needs the verdict and, optionally, a link to the record.

### 5.4 Bandwidth and storage estimates [I, arithmetic]

| Stream | Rate | Legero run (63 s) | SP run (152 s) | Triflex run (about 45 s) |
|---|---|---|---|---|
| Accelerometer, 3 axes, int16, 26.7 kHz | 160 KB/s (1.28 Mbit/s) | 10.1 MB | 24.3 MB | 7.2 MB |
| Same, decimated to 6.67 kHz (mount-limited band about 2.5 kHz) | 40 KB/s | 2.5 MB | 6.1 MB | 1.8 MB |
| Base-plate reference, 1 axis, 6.67 kHz | 13 KB/s | 0.8 MB | 2.0 MB | 0.6 MB |
| Microphone, 48 kHz, int16 | 96 KB/s | 6.0 MB | 14.6 MB | 4.3 MB |
| V and I, 2 x 48 kSPS, int24 in int32 (or decimated to 8 kSPS, int16) | 384 KB/s (32 KB/s) | 24 MB (2.0 MB) | 58 MB (4.9 MB) | 17 MB (1.4 MB) |
| Encoder latch trace, 2 kHz x 12 B | 24 KB/s | 1.5 MB | 3.6 MB | 1.1 MB |
| DUT trace (`PJTR`) | about 0.25 KB/s | 17 KB | 40 KB | 15 KB |
| Features, PSD summaries, metadata | per run | about 30 to 60 KB | about 60 to 120 KB | about 30 to 60 KB |

Plan: Phase 1 keeps full raw accelerometer and microphone for every unit of the pilot model for the first 4 weeks, then for a sample (for example 10 % plus every operator FAIL, every model outlier and every seeded unit); V and I are kept decimated to 8 kSPS except the start and reversal transients at full rate. That is about 15 to 25 MB per Legero run during the first weeks; at 300 units per day (an assumption, [Q10]) about 5 to 8 GB per day, about 1.5 TB per year of 250 working days before sampling; with sampling, about 150 to 250 GB per year. Wired Ethernet at the FE carries 1.3 to 5 Mbit/s of sustained raw data easily; Wi-Fi is acceptable for features only [I].

### 5.5 Upload reliability

- Store and forward: the FE writes each run to the microSD first (record file plus chunk index), then uploads; it deletes only after the collector acknowledges the SHA-256 of every chunk [I].
- Idempotency: `PUT /runs/<run_uuid>/chunks/<n>` with the chunk CRC; repeating an upload is harmless; the collector assembles and verifies the END block.
- Retries with exponential backoff and jitter; uploads pause while a run is capturing to keep the SD and network quiet.
- Backlog alarm: if the SD ring passes 70 % or the oldest unsent run is older than 24 h, the FE shows a warning on its status endpoint and the station light [I].
- The Prog's own trace is pulled by the collector (`GET /admin/jiga/trace`) after each run; if missed, the FE's sniffed copy covers it.

### 5.6 Time synchronization

The Prog has no wall clock today [V: no `sntp` or `settimeofday` in `main/`]. Add SNTP on the Prog and the FE (`esp_netif_sntp_init()`; default update every hour [E S29]; `CONFIG_LWIP_SNTP_UPDATE_DELAY=3600000` is already in `sdkconfig` [V]) against the factory NTP server or the collector PC [Q13]. Records carry UTC and `time_synced`; when not synced, the collector stamps the upload time and flags the record. Sub-run alignment uses the monotonic clocks and the shared frame sequence, never UTC.

### 5.7 Integrity and versioning

- Per-block CRC32 and a file CRC in the END block on the device; SHA-256 per chunk at the collector [I].
- Versions in every record: record schema, feature schema (list of feature ids and units), FE firmware, Prog firmware, artifact, test-table version, calibration ids.
- Immutable raw data: derived tables are recomputed from raw plus code version; never patched by hand.
- A data dictionary file (feature id, name, unit, definition, code version) is versioned with the feature code.

### 5.8 Privacy and security of the data path

- Operator identity is personal data under Brazil's LGPD (Law 13,709/2018) [E S40]: store a salted hash, keep the salt outside the dataset, limit retention, and use shift-level aggregates for operator comparisons.
- No secrets in logs or records: the API key and console credentials are inline constants that must not be logged [V `.kiro/steering/tech.md`]; the record never includes HTTP headers; `cert/` and the OTA key are untouched by this design.
- The Prog serves plain HTTP with basic auth on the LAN [V `main/admin_api.c`]; keep the data endpoints read-only and the stations on a factory VLAN; the FE-to-collector link can use HTTPS with a collector-issued token stored on the FE (not on the Prog).
- Artifacts that can change a verdict are signed (section 6.9); a LAN attacker with admin credentials can upload, but cannot make the Prog accept an unsigned artifact.

### 5.9 Labelling: the operator verdict is a noisy label

Sources of labels, in increasing cost and reliability [I]:

| Label | Coverage | Reliability | Use |
|---|---|---|---|
| Operator PASS/FAIL (today's process), plus an optional reason code from a short list | Every unit | Unknown; measure it | Weak label; never the only ground truth for "beats the operator" |
| Second operator, blind, on a sample (for example 5 % of units and every disagreement) | Sample | Gives the operator agreement (Cohen's kappa) | Estimates label noise |
| Expert re-inspection on a test stand (listening, feel, repeat run) | All system-flagged units, all operator FAILs, a random 2 % of PASS units | Good | Resolves disagreements |
| Teardown inspection | All confirmed FAILs and a small sample of PASS units | Best for mechanical faults | Fault class and severity |
| Seeded faults | Planned sets (section 1.6 column "Seed") | Known by construction | Detection-rate claims per class |
| Golden units | 2 to 3 per operator type, run every shift | Known good | Drift and fixture checks, never in training as normal production |
| Field returns and warranty claims linked by serial | Delayed, months | Good for escapes | Escape rate of operator and system |

Rules: record labels with provenance and timestamps in their own table; keep the operator blind to the system during shadow phases; review every disagreement within a week while the unit can still be found; estimate the operator's sensitivity and specificity from the seeded and teardown sets, and report system metrics against the resolved labels, not the raw operator labels [I].

### 5.10 Sampling plan, sample sizes and gauge R&R with re-mounting

Per stratum (central family x operator model x fixture), Phase 1 targets [I, rule of three and standard practice]:

| Purpose | Count | Why |
|---|---|---|
| First baseline of good units | 50 to 100 consecutive units over at least 5 shifts and 2 component lots | Mean and covariance of about 20 to 48 features need several times as many samples as features |
| False-reject bound at 1 % | 300 good units with no false reject (95 % bound) | Rule of three |
| Detection claim per seeded class | 29 units (90 %) or 59 units (95 %) with no miss | Rule of three; seeded units can be re-used after rework if the fault is reproduced, but count each mount as a new trial only if re-assembled |
| Golden units | Every shift, 3 runs each, re-mounted between runs | Drift and mount repeatability |
| Gauge R&R with re-mounting | 10 units (spanning good to marginal) x 3 operators x 3 re-mounts x 2 days | Crossed design; ANOVA variance components: unit, operator, re-mount (within operator), day, residual |

Acceptance of the measurement system (AIAG criteria): %GRR below 10 % acceptable, 10 to 30 % marginal or conditional, above 30 % unacceptable, and at least 5 distinct categories [E S38]. Apply them per feature; features above 30 % are dropped or replaced (for example by a tap-normalized version) before modelling. The re-mount component is the key number for the quick-release fixtures; if it dominates, redesign the mount before collecting more data [I].

Effect on thresholds and sample sizes [I]: if re-mount variance is σ_m² and unit-to-unit variance σ_u², a limit set at k standard deviations sees sqrt(σ_u² + σ_m² + σ_e²); a fault shift Δ is detectable only if Δ is well above that. Halving σ_m buys more separation than doubling the sample size.

### 5.11 Dataset balance

Faults are rare on a good line, so the natural data are 95 to 99 % good [I, Q5]. Train one-class models on good units only; train any supervised fault classifier on seeded faults plus confirmed defects with class weights. Never rebalance evaluation sets: report metrics at the natural prevalence and per fault class separately [I]. Keep lots, shifts, operators, fixtures and seasons represented in every split (section 6.4).

### 5.12 Data-quality gates and automatic rejection of bad captures

A failed gate makes the **capture** invalid; it never makes the **unit** a FAIL. Starting limits are placeholders to tune in Phase 1 [I].

| Gate | Check | Starting limit | Action |
|---|---|---|---|
| G1 Sensor present | `WHO_AM_I`, sample count of the first second | Exact id; count within 0.5 % of the estimated ODR | Invalid; alarm |
| G2 Self-test | IIS3DWB self-test [E S18] | Datasheet range | Invalid; replace the sensor block |
| G3 Orientation | Gravity vector vs. fixture reference | Angle below 4°, magnitude 1 g ± 2 % | Re-clamp once, then invalid |
| G4 Mount | Tap response: first resonance and band levels vs. the fixture's history | Resonance within ± 10 %, band levels within ± 3 dB | Re-clamp once, then invalid |
| G5 Ambient | Motor-off RMS, accelerometer and microphone | Below the 95th percentile of the station's idle history plus 6 dB | Wait and repeat the ambient window, then invalid |
| G6 FIFO | Overrun flags, sample gaps from the ODR fit | Zero | Segment invalid |
| G7 Clipping | Samples at full scale | Below 0.01 % | Segment invalid; review range |
| G8 Encoder | Jig encoder counts during motion segments; DUT/jig ratio in range | Above the minimum; ratio within the commissioning band | Invalid (coupler slip or not engaged) |
| G9 DUT link | Frame gaps, `dropped` in the trace | No gap above 500 ms; no drops | Record flagged |
| G10 Supply | Vrms and frequency | Within the station's nominal ± 10 % and ± 1 Hz | Invalid |
| G11 Clamp | Pressure during the run | Set point ± 5 % | Invalid |
| G12 Time and completeness | `time_synced`, all required blocks present, CRCs | All true | Record kept but excluded from training |

Gate statistics are themselves monitored: a rising invalid rate on one fixture means wear or a sensor problem (section 7).

### 5.13 Operator UX and error-proofing at the jig

- Keep the operator's sequence short: load, clamp (coupler engages with the clamp where possible), scan, start, watch, release. Every extra manual step costs seconds per unit and adds variation [I].
- Error-proofing: unit-present sensor in the nest; clamp-pressure switch; coupler-engaged switch; sensor-block seated switch; the FE refuses to arm with any switch open (in enforce mode the Stinger shows "fixture not ready"); automatic re-clamp request on G3/G4 failures.
- Feedback: a three-colour station light from the FE (ready, capturing, check fixture) and, in assist mode, the motion advisory text on the Stinger screen. The selector LCD of the Prog could show a result page after a run, but that changes the menu behaviour and needs approval [I].
- Shadow phases: the operator does not see the system result, so labels stay independent.
- Disagreement handling (assist and later): a unit where operator and system disagree goes to a quarantine rack for the expert re-inspection of section 5.9.
- Training: a one-page work instruction with photos of a correct mount and the light codes; the gauge R&R operators are the line operators, not engineers [I].

---

## 6. Machine learning

### 6.1 Problem framing

- **Unit of analysis:** one run, with features per segment kind (for example `FWD steady`, `REV steady`, `start`, `reversal`, `coast`), so a model compares like with like.
- **Primary task: one-class anomaly detection per stratum** (central family x operator model x fixture type), trained on good units, because faults are rare and not catalogued (user statement). Score = distance from the good population; limit from the false-reject budget.
- **Semi-supervised use of golden units and seeded faults:** golden units anchor the baseline and drift checks; seeded faults set and validate the limit (they are never in the training set of the one-class model).
- **Secondary task, later: supervised fault-class naming** for the classes with enough seeded and confirmed examples, to turn "abnormal" into an operator-readable cause.
- **Motor-type grouping:** single-phase models can share feature definitions across Legero, Híbrida and SP with separate baselines; inverter models need order-normalized features and their own baselines; BLDC is not modelled until a family is confirmed [I].

### 6.2 Features or raw data, and the model families

Start with engineered features (section 3.7): they are interpretable, small, cheap to compute on the FE and still usable on the short Triflex windows. Keep raw data from Phase 1 so learned representations can be tested later [I].

| Model | Input | Strengths | Weaknesses | Size on the device | Where it runs first |
|---|---|---|---|---|---|
| Per-feature z-score limits | Features | Transparent, trivial to explain | Ignores correlations; many false alarms when features correlate | Bytes | FE or Prog |
| **Mahalanobis distance with shrinkage covariance (Ledoit-Wolf)** | 20 to 48 features | Uses correlations, closed-form, one limit, top-feature explanation | Assumes one roughly elliptical cluster per stratum | 48 means + packed L⁻¹ = 4.9 KB | **FE (baseline model)** |
| Gaussian mixture | Features | Handles a few modes (lots, suppliers) | Needs more data; component count choice | A few KB | FE |
| Isolation forest | Features | No distribution assumption; used in the geared-motor EOL study [E S23] | Larger; explanation harder | 100 trees grown on 256-sample subsets (depth limit 8): up to 511 nodes per tree, about 30 k to 50 k nodes, about 250 to 400 KB at 8 B per node [I] | Collector first; FE flash if needed |
| One-class SVM | Features | Flexible boundary | Kernel tuning, support vectors grow with data | Tens of KB | Collector |
| Dense autoencoder | Log band and order spectra (about 64 to 256 values) | Learns spectral shape; reconstruction error per band explains | Needs hundreds to thousands of good units; drift-sensitive | 2 k to 50 k int8 weights | FE on the S3 with ESP-NN [E S33] |
| 1D-CNN or spectrogram CNN autoencoder | Raw or log-spectrogram | Can find patterns features miss | Data hungry, opaque, mount-sensitive | 50 k to 500 k parameters | Collector; S3 FE only after proof |
| Gradient boosting (supervised) | Features | Strong fault naming with seeded data | Needs labelled faults per class | Tens to hundreds of KB | Collector, then FE as rules or small trees |

Recommended progression [I]: z-score sanity checks → Mahalanobis per stratum (the Phase 2 baseline and the first deployed model) → isolation forest and an autoencoder as challengers on the same splits → supervised naming of the most frequent confirmed classes.

### 6.3 Offline training pipeline

- Tooling [I]: Python with NumPy, SciPy, pandas or Polars, scikit-learn (covariance shrinkage, isolation forest, one-class SVM, grouped cross-validation [E S37]), PyTorch for autoencoders, PyArrow for Parquet, and the same pure-C feature code compiled as a Python extension or a command-line tool, so offline and on-device features are bit-compatible.
- Single source of truth for features: the `jiga_feat.c` code computes features offline from raw records; any Python re-implementation is only for exploration and must match the C output in a regression test (tolerance 1e-4 relative).
- Experiment tracking: MLflow (https://mlflow.org/) or an equivalent, logging data snapshot id, feature schema, code commit, parameters, metrics and artifacts per run [I].
- Data versioning: DVC (https://dvc.org/) or immutable dated snapshots of the Parquet tables with a manifest of record hashes [I].
- Reproducibility: pinned environment (lock file), fixed random seeds, deterministic splits saved with the experiment, containerized training job.
- Outputs: a candidate artifact (profile or model plus limits, section 6.9), a validation report and the data snapshot id.

### 6.4 Validation

- **Grouped splits, no leakage:** runs of the same unit (re-runs, re-mounts, golden units) never span train and test; scikit-learn's `GroupKFold` guarantees the same group is not in both, and `StratifiedGroupKFold` also keeps class ratios [E S37]. Groups: unit serial first; then hold out whole lots, whole shifts, whole fixtures and a later time block to test generalization the way production will see it [I].
- **Temporal test:** the final test set is the most recent weeks, never shuffled into training [I].
- **Leakage traps to block:** features computed with statistics of the whole dataset (normalize with training-fold statistics only); golden units in the normal training data; seeded units re-run after rework counted as independent; operator label used as a feature [I].
- **Metrics:** detection rate (TPR) per fault class and overall; false-reject rate on resolved-good units; escape rate (field returns); ROC and, because faults are rare, precision-recall curves with their AUC; agreement with the operator (Cohen's kappa) and with the expert labels; per-stratum results, never only the pooled number [I].
- **Cost-weighted limit:** choose the limit t that minimizes C(t) = C_FR · FRR(t) · (1 − p) + C_esc · (1 − TPR(t)) · p, with p the defect prevalence, C_FR the cost of a false reject (re-test, handling) and C_esc the cost of an escape (field return, reputation) [Q14 for the costs]. Report the chosen point with confidence intervals (bootstrap over units).
- **Measurement-system gate before any model claim:** the gauge R&R of section 5.10 per feature; a model built mainly on features with %GRR above 30 % is rejected [E S38].
- **Comparison with the operator:** on the blind seeded set, compute the operator's and the system's detection rates on the same units with McNemar's test for paired proportions [I].

### 6.5 Mount-to-mount and fixture variability in the models

- Every record carries `fixture_id`, `mount_id`, `coupler_id`, cycle counts, clamp pressure, gravity vector and tap-response bands (section 5.2).
- Model options [I]: (a) per-fixture baselines when a fixture has enough data; (b) a pooled baseline with fixture-level offsets estimated from golden units (a random effect in a mixed model: feature = product effect + fixture offset + mount noise); (c) tap-normalized features (section 2.2) as inputs.
- Re-mount repeatability is measured continuously: golden units are re-mounted three times per shift; the within-unit spread across re-mounts is tracked per fixture (section 7.3).
- A new fixture or a repaired mount starts in a "qualification" state: its golden-unit runs must fall inside the pooled limits before its production runs count for training or enforcement.

### 6.6 Explainability for the operator

- Every non-pass result carries the top three contributing features (standardized contribution to the Mahalanobis distance, or reconstruction error per band) mapped to plain texts: "hum at 2x line (FWD)", "knocks at reversal", "slow start", "high start current", "rough in REV", "encoder count mismatch" [I].
- The 47-character reason goes to `/status` in enforce mode; the full explanation (texts, values, the unit's position against the good population as a percentile) goes to the result endpoint and the Stinger screen.
- For disagreement reviews, the collector shows the unit's spectrum against the good-population band, aligned per segment, with the audio of the microphone channel.

### 6.7 Limits per family, model and fixture

- One profile per (central family, operator model, fixture type); a profile key such as `LEGERO_V2/DZ_STARK_LEGERO/FX-DZ-A` [I].
- Limits start in shadow at the 99.9th percentile of the good population (high to avoid noise), and are tightened only with the cost-weighted analysis and the seeded-fault results.
- Separate limits for segment kinds where physics differs (FWD vs REV on worm gears loads different tooth flanks) [I].
- Never share a limit between single-phase and inverter families; share feature definitions, not baselines.

### 6.8 Model size, quantization and inference on ESP32 and ESP32-S3

| Runtime | Targets | Notes | Source |
|---|---|---|---|
| Feature rules and Mahalanobis in plain C (`jiga_judge.c`) | Any | 48 x 48 triangular solve: about 1,200 multiply-adds, microseconds | [I] |
| TensorFlow Lite Micro (esp-tflite-micro) | ESP32, S3, others; IDF release/v5.4 supported | int8 models; ESP-NN kernels plug in | [E S34] |
| ESP-NN kernels | S3 (assembly with vector instructions), ESP32 (generic, MAC16 for some convolutions) | Person-detection benchmark: S3 at 240 MHz 54 ms with ESP-NN versus 2,300 ms without; ESP32 380 ms with ESP-NN | [E S33] |
| ESP-DL | S3 and P4 (benchmarks published for these); needs IDF 5.3 or later; 8-bit, 16-bit and mixed quantization, `.espdl` format | Plain ESP32 support not stated in what was fetched | [E S35] |

Latency for this application [I]: the decision is needed once per run, after the run. A dense autoencoder on 256 log-spectral values (256-64-16-64-256, about 41 k int8 weights) costs about 41 k multiply-adds per segment kind, well under 10 ms even on the plain ESP32 with generic kernels. Latency is not a constraint; RAM and explainability are. Quantize to int8 with a calibration set from good units of every stratum; accept the int8 model only if its scores match the float model within the tolerance on the validation set (for example a rank correlation above 0.99 and the same decisions on all seeded units).

### 6.9 Deployment, shadow, A/B, rollback, registry and provenance

Artifact (what changes the verdict) [I]:

```
PJA1 header (64 B): magic, artifact type (profile | tflm | espdl), version (semver), created UTC,
                    target (fe-s3 | prog-esp32), feature-schema version, payload length, payload SHA-256
payload:           JSON or CBOR profile (strata, feature ids, means, L^-1, limits, mode per stratum,
                    quality-gate limits, reason texts) and an optional model blob
signature:         ECDSA P-256 over the header and payload, verified with a public key built into the firmware
```

- Delivery: through the admin endpoint into the standby slot of the existing `spiffs` data partition (Prog) or the FE's data partition; verify the signature and hash, then activate atomically by flipping a slot pointer. Rollback = activate the other slot. No firmware OTA is needed to change limits, so limits can be updated without re-validating the firmware [I].
- Code that interprets the artifact ships in firmware through the existing OTA path (`esp_encrypted_img` pre-encrypted images [V `main/ota_button.c`]); the artifact declares the minimum firmware and feature-schema versions it needs, and firmware refuses incompatible artifacts.
- The mode (`off`, `shadow`, `assist`, `enforce`) is part of the signed artifact, per stratum, so escalating to enforce is a signed, reviewed change rather than a switch anyone with admin access can flip.
- Shadow and champion-challenger: the FE can hold a champion and a challenger artifact; both score every run; only the champion's verdict counts; both scores go into the record.
- A/B across stations: roll out a new champion to one station first, compare its metrics with the others for an agreed number of runs, then extend.
- Registry and provenance [I]: a registry table (or MLflow model registry) per artifact: id, version, parent, training snapshot id, record hashes, feature-schema version, code commit, metrics on the frozen test set, approval (who, when), deployment history per station. Every run record carries the artifact id and SHA-256 that judged it, so any decision can be traced back to its data and code.

---

## 7. Seasonal and long-term updating

### 7.1 Sources of drift

| Source | Effect on the signals | Time scale | Handling |
|---|---|---|---|
| Ambient temperature | Grease and oil viscosity change drag, current, start time, coast-down; housing stiffness and mount pad stiffness change band levels | Daily and seasonal | Covariate correction (7.6); golden checks |
| Humidity | Nylon gear wheels (PPA uses nylon and nylon-with-metal-core wheels [E S9, S10, S11]) absorb water and change dimensions and stiffness, so mesh clearance and mesh vibration drift [I, material behaviour; magnitude to measure] | Seasonal | RH as covariate; seasonal baseline review |
| Lubricant batch or supplier | Drag and damping | Event | Lot id in the record; event retraining trigger |
| Mains voltage and frequency | Single-phase torque and slip change with voltage; frequency moves the 2x-line band | Hourly | Measured Vrms and f as covariates; bands follow the measured frequency |
| Fixture wear: nest, clamp pad, coupler, swing-in gear | Mount transfer function and coupler ripple drift slowly | Weeks to months | Cycle counts, golden-unit trends, tap-response trends, maintenance by count |
| Re-mount variation and operator habits | Spread grows, offsets appear per operator | Days | Re-mount repeatability per shift; retraining of operators |
| Sensor drift or damage | Sensitivity change, offset, broken cable | Event or slow | Shaker check; self-test; drop detection |
| New component batches or suppliers (motors, bearings, gears, capacitors) | Real product shift, may be acceptable | Event | Lot ids; population-shift alarms; engineering review before re-baselining |
| Tooling or process changes on the line | Product or fixture shift | Event | Change log; mandatory re-qualification |
| DUT firmware changes (central) | Ramps, timing, unknown bytes | Event | Central firmware version in the record (from the pop-up text or the jig link) [Q] |

### 7.2 Drift detection

Run all of these per stratum and per fixture on the collector, daily, and on the golden-unit runs after each shift check [I unless marked]:

- **EWMA on key features and on the anomaly score:** z_t = λ·x_t + (1 − λ)·z_{t−1}, with λ usually 0.2 to 0.3 and variance ≈ λ/(2 − λ)·s² for control limits [E S36]. Use λ = 0.2 on golden-unit features (sensitive to slow fixture drift) and λ = 0.05 on production means (seasonal drift).
- **CUSUM** for small persistent shifts: S_t = max(0, S_{t−1} + (x_t − μ0)/σ − k), alarm when S_t > h; start with k = 0.5 and h = 4 to 5 (standard choices for detecting a one-sigma shift) [I].
- **Shewhart limits** (± 3σ) on golden-unit runs and on gate failure rates per fixture.
- **Population stability index** on each feature, weekly against the training snapshot: PSI = Σ (a_i − e_i)·ln(a_i / e_i) over deciles; the common rule of thumb reads below 0.1 as stable, 0.1 to 0.25 as moderate and above 0.25 as a large shift [I, industry rule of thumb, not fetched].
- **Score distribution monitoring:** weekly median and 99th percentile of the anomaly score on resolved-good units; the false-reject rate in shadow (what the system would have rejected).
- **Separation of causes:** if golden units drift with production, suspect the fixture or the environment; if production drifts and golden units do not, suspect the product (lots, suppliers).

### 7.3 Golden and challenge units every shift

- Golden units: 2 to 3 known-good units per operator type, stored on the line at line conditions, run 3 times each at the start of every shift with re-mounting between runs. Their features must stay inside their own control limits; a failure blocks enforce mode on that fixture until fixed [I].
- Challenge units ("limit samples"): one or two units with a reproducible, documented fault (for example the -50 % capacitor or the loose-screw kit), run once per shift or once per day; the system must flag them. This proves the detector still works, not just that it is quiet [I].
- Retire and replace golden units on a schedule (their own wear changes them); new golden units overlap the old ones for at least two weeks.

### 7.4 Automatic baseline re-estimation, with guardrails

A rolling update keeps the baseline current with slow, acceptable drift; guardrails stop it from learning a fault or a fixture problem [I]:

1. Candidates: runs that passed every gate, were PASS by the operator and by the current model with a margin (score below 50 % of the limit), not quarantined, with resolved labels where available.
2. Window: the last N candidate runs per stratum (for example N = 500, minimum 200), weighted towards recent data.
3. Guardrails: the new mean may move at most 0.5 σ per feature per week, the covariance determinant at most ± 20 %; golden units must pass under the new baseline; challenge units must still be flagged; no update while any fixture of the stratum has an open golden or gate alarm.
4. Output: a new candidate artifact, signed only after an automatic report and a human approval for enforce-mode strata; shadow strata can auto-update.
5. Audit: every update stores its input snapshot ids, the guardrail results and the approver.

### 7.5 Retraining triggers and cadence

| Trigger | Action |
|---|---|
| Calendar: start of each season (four times a year) and before the hottest and the most humid months | Review drift reports; retrain with the last 12 months, weighting the same season of the previous year |
| PSI above 0.25 on any top feature, or the score's 99th percentile up 30 % | Investigate; retrain or re-baseline after the cause is known |
| New component supplier or lot of motors, gears, bearings, capacitors, grease | Shadow the new lot for its first 50 to 100 units; retrain if the shift is accepted by engineering |
| New fixture, fixture repair, sensor replacement | Re-qualify with golden units; per-fixture offsets re-estimated |
| New central firmware or jig-table change (J6 calibration, J11 to J13 fixes) | Segment timing changes: re-baseline the affected strata |
| Confirmed escape (field return) or missed challenge unit | Root cause; add the fault to the seeded set; retrain the supervised part |

### 7.6 Covariate compensation

- Fit, on good units, a simple model per feature: x = β0 + β1·(T_amb − 20 °C) + β2·(T_motor − T_amb) + β3·(Vrms/V_nom − 1) + β4·(RH − 50 %) + fixture offset + ε, and score the residual ε instead of x [I]. Keep it linear and per stratum; check the coefficients each season (a changing β1 is itself a drift signal).
- Physics-based normalizations where they exist: bands placed at the measured shaft speed and line frequency; current features divided by the expected value at the measured voltage; coast-down time normalized to the measured start speed [I].
- Do not compensate covariates that a fault also changes (for example the motor temperature rise during the run) [I].

### 7.7 Champion and challenger, change control, audit trail, rollback

- Champion and challenger run side by side on the FE (section 6.9); promotion needs (a) at least the champion's detection on seeded and challenge units, (b) a false-reject rate no higher on the last N resolved-good units, (c) golden-unit stability, and (d) sign-off by quality engineering.
- Change control: every artifact, firmware, fixture and threshold change gets a change record (what, why, evidence, approver, stations, date); enforce-mode changes need two approvers [I].
- Audit trail: each run record names the firmware, artifact, fixture and calibration that judged it (section 5.2); the registry keeps every artifact forever.
- Rollback: one admin call activates the previous artifact slot (section 3.10); firmware rollback stays with the existing OTA rollback [V `sdkconfig.defaults` `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`].

---

## 8. Roadmap, risks, costs, open questions

### 8.1 Phased roadmap

| Phase | Deliverables | Entry criteria | Exit criteria | Effort (engineer-days) and calendar |
|---|---|---|---|---|
| **0. Scoping and logging the ignored DUT bytes** | Answers to the open questions of 8.4; Saleae captures and decode script for one run per family (also answers J1, J6); optional firmware trace (`jiga_trace`, `GET /admin/jiga/trace`) with host tests; heap and CPU from `GET /info` during a jig run and a TLS download; fixture access survey and tap tests on 3 units per operator type; seed fault list v1 agreed | User go-ahead | Fault list v1, motor and operator mapping per family, shaft and mount access known, DUT byte meanings known or ruled out, cost ceiling and data path decided | 8 to 14 d; 2 to 3 weeks |
| **1. Shadow-mode data logging** | FE prototype (S3 devkit, IIS3DWB board, base-plate reference, MEMS microphone, CT and voltage transformer with a 24-bit ADC, jig encoder where possible, T/RH); clamp-integrated mount, tapper, guards; collector service and database; operator verdict capture; golden and challenge units; seeded-fault kit; gauge R&R with re-mounting | Phase 0 exit; safety review of the fixture; IT approval of the network path | At least 300 good units per pilot stratum, at least 10 seeded classes x 10 to 30 units, GR&R done, gate pass rate at least 98 % | 30 to 45 d engineering (FE firmware 10 to 15, collector 6 to 10, fixture design 8 to 12, studies 6 to 8); 6 to 10 weeks calendar |
| **2. Offline model** | Feature selection, Mahalanobis baseline per stratum, challengers, cost-weighted limits, validation report against the operator, first signed artifact | Phase 1 exit | Detection per class at least the operator's on the blind seeded set at FRR within the agreed limit, with confidence; per-stratum go or no-go | 12 to 20 d; 3 to 5 weeks |
| **3. Assisted decision** | Scoring on the FE in assist mode, advisory on the Stinger screen, disagreement quarantine and review loop, drift monitoring live | Phase 2 go; Stinger team agreement on the advisory channel | Four or more weeks with stable FRR, confirmed catches the operator missed, no unexplained drift | 10 to 15 d; 4 to 8 weeks of running |
| **4. Autonomous PASS/FAIL** | Enforce mode per validated stratum and fault class, retest policy, change control, retraining cadence in place | Phase 3 exit; quality sign-off; Stinger handling of the new reasons | KPIs reviewed monthly: FRR, escapes, golden stability | 5 to 10 d plus sign-off |

### 8.2 Risk table

| # | Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|---|
| R1 | Quick-release mount variability swamps the fault signal | High | High | Clamp-integrated mount, controlled force, tap normalization, GR&R before modelling |
| R2 | Shaft end not reachable at the test stage | High | Medium | Output-side coupling on DZ; microphone and current instead of the motor-end encoder |
| R3 | Too few real and seeded faults to prove the claim | Medium | High | Seeded-fault kit, challenge units, longer Phase 1 |
| R4 | Jig protocol details change after bench validation (J1 to J13) | High | Medium | Version the test tables in the record; re-baseline on change |
| R5 | Rotating coupler or clamp injures an operator | Low | High | NR-12 guarding and interlocks [E S39], zero-speed release, safety review |
| R6 | Mains-side measurement or ground loops create a shock hazard or noise | Low to medium | High | CT and transformer isolation, isolated UART tap, safety review |
| R7 | EMI from inverter drives corrupts sensor data | Medium | Medium | Digital sensors, short SPI, differential encoder, shielding, gate G6 to G8 |
| R8 | Added work disturbs the jig link timing or Wi-Fi | Low | High | Option B keeps the Prog almost unchanged; timing regression test (3.15) |
| R9 | Stinger contract broken by new texts or fields | Low | High | No new `/status` fields; reasons only in enforce mode after agreement |
| R10 | NVS or partition change hits fielded Prog units | Low (by design) | High | No NVS keys, no partition change; flags in 3.11 |
| R11 | Drift (season, lots, fixture wear) raises false rejects | High | Medium | Section 7 procedures |
| R12 | Label noise from operator verdicts misleads training | High | Medium | Resolved labels, blind second inspection, seeded faults |
| R13 | Operator acceptance | Medium | Medium | Shadow first, plain explanations, quick fixture |
| R14 | Data volume or network policy blocks uploads | Medium | Medium | Sampling plan, local collector, IT agreement early |
| R15 | Cost exceeds value (low current escape rate) | Medium | Medium | Quantify escapes in Phase 0; stop at Phase 2 if the gain is small |

### 8.3 Cost classes per station [I, order of magnitude; quotes needed]

| Class | Content | Order of cost |
|---|---|---|
| A, minimal | Microphone and hood, clamp CT and transformer with ADC, FE on an S3 devkit, T/RH | Under USD 500 plus engineering |
| B, recommended pilot | Class A plus clamp-integrated IIS3DWB blocks (2), tapper, jig encoder with coupler and guards, pneumatic clamp and nest, FE board | USD 1,000 to 4,000 per station plus engineering |
| C, commercial EOL NVH system | Turnkey NVH test benches built for e-drives (examples in R2) | Far above the value for a gate-motor jig [P R2 S16-S20] |

Engineering time (sections 4.5 and 8.1) dominates the hardware cost at one or two stations.

### 8.4 Open questions for the user and PPA engineering

| # | Question | Why it matters |
|---|---|---|
| Q1 | What exactly is the unit under test: the central alone on a jig motor, the motor-gearbox on a jig central, or the complete operator? | Decides what the fixture touches and what a FAIL means |
| Q2 | At which assembly stage does the jig run, and are covers, rail or spindle fitted then? | Shaft and mount access |
| Q3 | Motor type and existence of Agility Axis V1.0 to V1.2 and Triflex Facility Axis; which Connect variants (standard, 24V, Brushless) are built | Strata and BLDC scope |
| Q4 | Which operator models each central family drives on this line, and their volumes | Fixture types and stratum sizes |
| Q5 | Scrap and rework records of the last 6 to 12 months, by family and cause; which faults the operator catches or misses; field-return rate | Replaces the proposal of 1.6; sets the value |
| Q6 | Is the motor shaft end (fan end) reachable at test time; shaft end geometry (flat, key, centre hole) | Motor-end encoder feasibility |
| Q7 | Meaning of the ignored jig-link bytes, in particular `AD_Tst_Cp` and `StJiga0..3`; can the central report current or fault bits during a jig session | Possible software-only channels |
| Q8 | DUT encoder: counts per motor or output revolution, sensor type, levels, supply, connector pinout, whether a T-adapter is allowed | DUT A/B tap |
| Q9 | Stinger: tolerance to new `/status` fields or messages on a PASS, how a retest or "measurement invalid" should be reported, the enforce-mode policy when sensing is unavailable | Section 3.9 |
| Q10 | Line takt and the test-time budget per unit; units per day per station | Cycle time, storage |
| Q11 | Gearbox data: stages, tooth counts, wheel materials, bearings and their positions | Mesh and bearing frequencies |
| Q12 | Inverter PWM carrier frequency; BLDC pole and slot counts | Order tables and anti-alias design |
| Q13 | Factory network: VLAN, NTP server, where data may be stored, whether it may leave the plant and how | Section 5.3, 5.6 |
| Q14 | Cost of a false reject and of an escape | Cost-weighted limit |
| Q15 | Cost ceiling per jig station | Class A or B |
| Q16 | Who mounts the sensors (operator, automatic fixture), and the override rule for a system FAIL | Fixture design, process |
| Q17 | Who owns the electrical and machine safety review | Mains measurement, guarding |
| Q18 | Operator-data policy under LGPD (pseudonymization, retention) | Section 5.8 |
| Q19 | Central firmware versions in production and how to read them | Drift and re-baselining (7.1) |
| Q20 | Calibrated value of `JIGA_MS_PER_U` (J6) and the bench validation of J1 to J13 | Every segment duration in this report scales with it |

### 8.5 Next recommended step

Hold the Phase 0 workshop with the line and the central firmware team to answer Q1 to Q8 and Q10. In the same week, capture one Legero run and one Full Range run on UART2 with the Saleae (both directions), decode every byte against the row timeline, and read `GET /info` during a run. Then tap-test three units of the pilot operator type at the candidate contact points. These results decide the Phase 1 fixture design and the sensor list.

---

## 9. Appendices

### Appendix A. Sources (all accessed 2026-11-30)

Verified in this pass:

- S1 PPA technology SP: https://www.ppa.com.br/brasil/technologies/sp
- S2 PPA technology Jetflex: https://www.ppa.com.br/brasil/technologies/jetflex
- S3 PPA technology Jetflex Brushless: https://www.ppa.com.br/brasil/technologies/jetflex-brushless
- S4 PPA Agility Híbrida central: https://www.ppa.com.br/brasil/products/centrais-de-comando/mono/agility-hibrida
- S5 PPA Triflex Facility central: https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-facility
- S6 PPA Triflex Connect central: https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-connect
- S7 PPA Triflex Connect 24V: https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-connect-24v
- S8 PPA Triflex Fullrange: https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-fullrange-1
- S9 PPA BV Potenza Legero: https://ppa.com.br/brasil/products/automatizadores-basculantes/bv-potenza/bv-potenza-legero
- S10 PPA BV Levante Jetflex: https://www.ppa.com.br/brasil/products/automatizadores-basculantes/bv-levante/bv-levante-jetflex
- S11 PPA BV Levante Mono: https://www.ppa.com.br/brasil/products/automatizadores-basculantes/bv-levante/bv-levante-mono
- S12 PPA BV Portale Jetflex Brushless: https://www.ppa.com.br/brasil/products/automatizadores-basculantes/bv-portale/bv-portale-jetflex-brushless
- S13 PPA DZ Stark SP: https://www.ppa.com.br/brasil/products/automatizadores-deslizantes/dz-stark/dz-stark-sp
- S14 PPA Levante Axis launch news: https://www.ppa.com.br/brasil/news/geral/ppa-lanca-levante-axis-novo-automatizador-para-portoes-basculantes-focado-em-velocidade-versatilidade-e-eficiencia-de-instalacao
- S15 PPA Triflex Full Range manual P30906 Rev 10 (PDF, text extracted in memory): https://media.ppa.com.br/files/P30906_Manual_Triflex_Full_Range_REV10_1770756146901.pdf
- S16 PPA Triflex Facility manual P04902 Rev 5 (PDF, text extracted in memory): https://media.ppa.com.br/files/P04902_Central_TriflexFacility_REV5_1762797271370.pdf
- S17 ST IIS3DWB product page (search-result text; the page itself timed out): https://www.st.com/en/mems-and-sensors/iis3dwb.html
- S18 ST IIS3DWB datasheet (PDF, text extracted in memory): https://www.st.com/resource/en/datasheet/iis3dwb.pdf
- S19 Analog Devices ADXL1001/ADXL1002 (search-result text): https://www.analog.com/en/products/adxl1002.html
- S20 Analog Devices ADXL354/ADXL355 datasheet and product page (search-result text): https://www.analog.com/media/en/technical-documentation/data-sheets/adxl354_adxl355.pdf ; https://www.analog.com/jp/products/adxl355.html
- S21 Analog Devices EVAL-ADCM (ADcmXL3021) (search-result text): https://www.analog.com/en/resources/evaluation-hardware-and-software/evaluation-boards-kits/eval-adcm.html
- S22 PCB Piezotronics, accelerometer mounting: https://www.pcb.com/resources/technical-information/mounting
- S23 Acoustic anomaly detection for geared-motor EOL testing, arXiv 2211.01716 (abstract): https://arxiv.org/abs/2211.01716
- S24 ISO 20816-1:2016 abstract: https://www.iso.org/standard/63180.html
- S25 ESP-IDF v5.4.4, ESP32-S3 GPIO: https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32s3/api-reference/peripherals/gpio.html
- S26 ESP-IDF v5.4.4, ESP32 GPIO: https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32/api-reference/peripherals/gpio.html
- S27 ESP-IDF v5.4.4, ESP32-S3 SPI master: https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32s3/api-reference/peripherals/spi_master.html
- S28 ESP-IDF v5.4.4, ESP32 PCNT: https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32/api-reference/peripherals/pcnt.html
- S29 ESP-IDF v5.4.4, system time and SNTP: https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32/api-reference/system/system_time.html
- S30 ESP-DSP benchmarks (cycle counts per chip): https://docs.espressif.com/projects/esp-dsp/en/latest/esp32/esp-dsp-benchmarks.html
- S31 ESP32-S3-WROOM-1/1U datasheet (PDF, text extracted in memory): https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf
- S32 esp_encrypted_img 2.7.1: https://components.espressif.com/components/espressif/esp_encrypted_img/versions/2.7.1
- S33 ESP-NN: https://github.com/espressif/esp-nn
- S34 esp-tflite-micro: https://github.com/espressif/esp-tflite-micro
- S35 ESP-DL: https://github.com/espressif/esp-dl
- S36 NIST/SEMATECH e-Handbook, EWMA control charts: https://www.itl.nist.gov/div898/handbook/pmc/section3/pmc324.htm
- S37 scikit-learn, cross-validation (GroupKFold, StratifiedGroupKFold): https://scikit-learn.org/stable/modules/cross_validation.html
- S38 Minitab, measurement system acceptability (AIAG ndc ≥ 5): https://support.minitab.com/en-us/minitab/help-and-how-to/quality-and-process-improvement/measurement-system-analysis/supporting-topics/gage-r-r-and-wheeler-s-emp-studies/is-my-measurement-system-acceptable/ ; MetricGate, AIAG %GRR bands: https://metricgate.com/docs/gauge-rr-anova-method/
- S39 NR-12, Ministério do Trabalho e Emprego: https://www.gov.br/trabalho-e-emprego/pt-br/acesso-a-informacao/participacao-social/conselhos-e-orgaos-colegiados/comissao-tripartite-partitaria-permanente/normas-regulamentadora/normas-regulamentadoras-vigentes/norma-regulamentadora-no-12-nr-12
- S40 LGPD, Lei 13.709/2018: https://planalto.gov.br/ccivil_03/_ato2015-2018/2018/lei/l13709.htm
- S41 ST community, IIS3DWB FIFO watermark example: https://community.st.com/mems-sensors-48/how-config-iis3dwb-to-fifo-mode-with-watermark-38754

Carried over from R2 and not re-fetched here (URLs in R2 section 7): Siemens EOL NVH article (R2 S13), the arXiv paper details beyond the abstract (R2 S14), BMW/Fraunhofer DAGA 2021 (R2 S15), SOLO EOL bench (R2 S16), commercial EOL systems (R2 S17 to S20), B&K BO0269 (R2 S28), magnetostriction (R2 S29), Vib Matters (R2 S30), worm-gear vibration (R2 S31), BLDC cogging (R2 S32), Hall faults (R2 S33, S34), MCSA (R2 S36), spare-parts lists (R2 S37), Triflex Connect Brushless snippet (R2 S38), ISO 10816-1 class table (R2 S24), ISO 21940-11 (R2 S26), IEC 60034-14 (R2 S27), complaint pages (R2 S11a to S11e).

### Appendix B. Glossary

| Term | Meaning |
|---|---|
| Central | PPA control board (Agility, Triflex) that drives the motor; the DUT side of the jig link |
| Operator (automatizador) | The complete gate drive: motor, gearbox, output (pinion, spindle or arm) |
| Jig link | UART2 at 9,600 8N1 between the Prog and the central, jig protocol, lockstep |
| U | The jig's wait unit; `JIGA_MS_PER_U` = 5 ms, uncalibrated (J6) |
| FE | Sensor front end: the jig-side board with its own MCU proposed here |
| Jig encoder | The temporary encoder of the fixture (this report); DUT encoder = the central's own encoder in the gearbox |
| Stratum | Central family x operator model x fixture type; one baseline each |
| Segment | Part of a run with one motor command (FWD, REV, OFF, REST, ...) |
| ODR | Output data rate of a digital sensor |
| PCNT | ESP32 pulse-counter peripheral, used as a quadrature decoder |
| Welch PSD | Power spectral density averaged over overlapping windowed FFT frames |
| Zoom path | Low-pass, decimate, then FFT: fine resolution over a low band |
| Envelope spectrum | Spectrum of the rectified, band-passed signal; shows repetition rates of impacts |
| Order | Multiple of the shaft rotation frequency |
| Crest factor, kurtosis | Peak over RMS; fourth standardized moment (3 for Gaussian noise, 1.5 for a sine) |
| Mahalanobis distance | Distance from the good-population mean scaled by its covariance |
| MCSA | Motor current signature analysis |
| GR&R, %GRR, ndc | Gauge repeatability and reproducibility, its share of the total variation, number of distinct categories |
| FRR, TPR | False-reject rate on good units, detection rate on faulty units |
| PSI, EWMA, CUSUM | Population stability index; exponentially weighted moving average; cumulative sum control chart |
| Golden unit, challenge unit | Known-good reference unit; unit with a known reproducible fault |
| Shadow, assist, enforce | Modes: measure only; advise the operator; decide PASS/FAIL |
| Artifact | Signed file with profiles, limits, mode and optional model, loaded without a firmware update |

### Appendix C. Record and message schemas

**C.1 Binary run record `PJR1` (little-endian)**

```
File header, 32 bytes
  0  u32  magic       0x31524A50 ("PJR1")
  4  u16  schema      1
  6  u16  header_len  32
  8  u8[16] run_uuid
 24  u32  flags       bit0 time_synced, bit1 raw blocks present, bit2 shadow mode
 28  u32  crc32       of bytes 0..27

Block, repeated
  0  u8   type        see jiga_blk_t (section 3.3)
  1  u8   version     per block type
  2  u16  reserved    0
  4  u32  length      payload bytes
  8  ...  payload
 8+n u32  crc32       of the block header and payload

END block (type 0x7F), payload 12 bytes: u64 total_bytes_before_end, u32 crc32_of_all_previous_bytes

SEGMENTS payload: u16 count, then per segment: u8 kind, u8 cycle, u8 row, u8 flags (bit0 valid),
                  u8 cmd1, u8 cmd2, u16 reserved, i64 t_start_us, i64 t_end_us          (24 B each)
ACC_FEAT payload: u16 segment_index, u8 axis, u8 feature_schema, then float32 values in schema order
ACC_RAW payload:  u16 chunk_no, u8 axes, u8 format (0 = int16), f32 fs_hz, i64 t_first_us, samples
DUT_TRACE payload: the PJTR buffer of section 3.3, byte for byte
QUALITY payload:  u8 count, then per gate: u8 gate_id, u8 result, f32 value, f32 limit
VERDICT payload:  u8 mode, u8 quality, u8 verdict, f32 d2, f32 d2_limit, 3 x (u16 feat_id, f32 z),
                  char[48] reason, char[32] artifact_id, u8[32] artifact_sha256
```

**C.2 Metadata block (`META_JSON`), example**

```json
{
  "schema": "pjr/1",
  "run_uuid": "5f0c9a1e7d3b4c21a8e0f6b2c4d6e8f0",
  "stinger": {"id": 1234, "produto": "F02303100", "cliente": "008249", "estado": "SP"},
  "unit": {"serial": "PPA-24-118833", "lot": "L2611-07", "operator_type": "DZ_STARK_LEGERO"},
  "test": {"family": "pop", "test": "legero", "model": "LEGERO_V2", "popup": "AGILITY LEGERO V2.5",
           "ms_per_u": 5, "table_version": "jiga_pop.c@8cde41c"},
  "prog": {"fw": "1.0.0", "elf_sha256": "9a1c...", "hw": 2, "mac": "02:AB:CD:EF:01:23"},
  "fe": {"board": "FE-A1", "fw": "0.4.2", "serial": "FE-07", "artifact": "legero-dz-2027.01.3"},
  "sensors": [
    {"kind": "acc", "part": "IIS3DWB", "serial": "ACC-0031", "range_g": 8, "cal_id": "C-2026-11-02", "position": "clamp_jaw_radial"},
    {"kind": "acc_ref", "part": "IIS3DWB", "serial": "ACC-0032", "position": "base_plate"},
    {"kind": "mic", "part": "MEMS-I2S", "serial": "MIC-0007", "distance_mm": 80},
    {"kind": "vi", "ct": "CT-20A-0412", "vt": "VT-0099", "cal_id": "C-2026-10-28"},
    {"kind": "enc_jig", "ppr": 1024, "coupling": "output_gear", "coupler_id": "CPL-07"}
  ],
  "fixture": {"station": "L2-J3", "fixture_id": "FX-DZ-A-02", "mount_id": "MT-02-A", "mount_cycles": 18234,
              "coupler_cycles": 9921, "clamp_bar": 5.48, "remounts_this_run": 0},
  "mount_check": {"gravity_g": [0.012, -0.998, 0.031], "tap_f1_hz": 2140.0, "tap_band_db": [-12.1, -9.8, -7.5], "ambient_rms_g": 0.0021},
  "people": {"operator_pseudo_id": "op-7f3a91", "shift": "B"},
  "env": {"t_amb_c": 24.8, "rh_pct": 61.0, "t_motor_start_c": 25.9, "t_motor_end_c": 29.4, "v_rms": 219.4, "f_hz": 59.98},
  "time": {"utc_start": "2026-11-30T14:03:22.415Z", "utc_end": "2026-11-30T14:04:27.902Z", "synced": true,
           "prog_mono_start_us": 81234567, "fe_mono_start_us": 4412093321},
  "jig": {"pass": true, "reason": ""}
}
```

**C.3 Profile artifact payload (JSON form, before signing), example**

```json
{
  "artifact": "legero-dz-2027.01.3", "type": "profile", "created_utc": "2027-01-14T10:00:00Z",
  "min_fe_fw": "0.4.0", "feature_schema": 3, "training_snapshot": "snap-2027-01-10-a",
  "strata": [{
    "key": "LEGERO_V2/DZ_STARK_LEGERO/FX-DZ-A", "mode": "shadow",
    "features": ["acc_r_fwd_rms_g", "acc_r_fwd_line2x_db", "acc_r_rev_kurt", "acc_r_rev_band_2k_db",
                 "cur_fwd_irms_a", "cur_fwd_pf", "cur_start_peak_a", "enc_fwd_t_rise_s", "enc_off_tau_s"],
    "covariates": {"t_amb_c": [0.012, -0.03, 0.0, 0.004, 0.0, -0.002, 0.003, 0.004, -0.01]},
    "mean": [0.081, -21.4, 3.2, -38.0, 2.61, 0.92, 9.8, 0.62, 1.9],
    "inv_chol_packed": ["... 45 values ..."],
    "d2_limit": 31.4, "z_explain": 2.5,
    "gates": {"G3_angle_deg": 4.0, "G4_f1_tol": 0.10, "G7_clip_frac": 0.0001},
    "reasons": {"acc_r_fwd_line2x_db": "motion: hum at 2x line (fwd)", "acc_r_rev_kurt": "motion: knocks in reverse"}
  }]
}
```

**C.4 Collector tables (minimum)**

| Table | Key | Content |
|---|---|---|
| `runs` | `run_uuid` | Metadata columns of C.2, record path, SHA-256, upload time |
| `segments` | `run_uuid`, `index` | Kind, cycle, row, times, valid |
| `features` | `run_uuid`, `segment`, `channel`, `feature_id` | Value, feature-schema version |
| `quality` | `run_uuid`, `gate` | Result, value, limit |
| `verdicts` | `run_uuid`, `artifact` | Mode, score, limit, verdict, reason (champion and challenger rows) |
| `labels` | `label_id` | `run_uuid` or serial, source (operator, second operator, expert, teardown, seeded, field), class, severity, who, when, confidence |
| `fixtures` | `fixture_id`, `mount_id`, `coupler_id` | Commissioning data, maintenance log, cycle counts |
| `artifacts` | `artifact_id` | Registry fields of section 6.9 |

### Appendix D. Checklist for the future implementer

Before any code:

- [ ] Phase 0 answers recorded for Q1 to Q10 (section 8.4); seed fault list replaced or confirmed by the line data.
- [ ] `JIGA_MS_PER_U` calibrated (J6) or every duration in this report treated as scaled.
- [ ] Safety review booked for the fixture (NR-12 guarding [E S39]) and the mains measurement.
- [ ] Network path, NTP server and data retention agreed with IT; LGPD handling agreed [E S40].

Prog firmware (small, Phase 0b and later):

- [ ] Add `phase`, `row`, `moving` to `jiga_out_t`; fill them in `jiga_pop.c` and `jiga_triflex.c` `fill_out()`; the existing 452 host checks still pass under both `JIGA_PRODUTO_CHECK_ENABLED` values.
- [ ] Add `jiga_seg`, `jiga_trace`, `jiga_rec` (pure C) to `main/CMakeLists.txt` `SRCS` and to `$srcs` in `tests/run_host_tests.ps1`, with their host suites.
- [ ] Hook the trace into `read_responses()` and the step-change branch of `run_test()` without any blocking call; keep the safe stop and bridge resume first on every exit.
- [ ] Add the read-only endpoints through `http_log_register()`; raise `max_uri_handlers` (16 today, 15 used) and keep `HTTP_LOG_MAX_URIS` (24) consistent.
- [ ] No new NVS keys and no `NVS_SCHEMA_VERSION` change without the user's decision; no `partitions.csv` change.
- [ ] Build with `.\scripts\build.ps1`; confirm `Project build complete.` and `build\prog_wifi.bin`; check the image size against the 0x1E0000 slot.
- [ ] Bench timing regression on UART2 (median shift below 1 ms, no gap above 100 ms).

Front end (Phase 1):

- [ ] Confirm the IIS3DWB multi-word FIFO burst read in the datasheet before choosing the drain design [H].
- [ ] Initialize the SPI bus from the core that runs the drain task [E S27]; use `SPI_DMA_CH_AUTO`.
- [ ] No flash writes during capture windows; FIFO overruns marked, never patched.
- [ ] Estimate the real ODR from watermark timestamps; never use the nominal rate in frequency math.
- [ ] Gates G1 to G12 implemented and logged; a failed gate never fails a unit.
- [ ] Records: per-block CRC, END block, chunked resumable upload, SHA-256 at the collector.
- [ ] Isolated UART tap; CT and transformer as the only mains interfaces; ESD protection on all external lines.

Fixtures:

- [ ] Locating nest, regulated clamp with pressure sensing, clamp-integrated sensor block, base-plate reference, tapper.
- [ ] Coupler error budget measured (runout, backlash, slip) on a reference unit; zero-speed release interlock.
- [ ] IDs and cycle counters for fixture, mount and coupler; maintenance intervals by count.

Data and ML:

- [ ] Labels in a separate append-only table with provenance; operator blind during shadow.
- [ ] Gauge R&R with re-mounting per feature (AIAG bands [E S38]) before modelling.
- [ ] Grouped and temporal splits [E S37]; cost-weighted limit; per-stratum reports.
- [ ] Signed artifacts, champion and challenger, slot rollback, registry entries with data and code provenance.
- [ ] Drift monitors (EWMA [E S36], CUSUM, PSI), golden and challenge units every shift, seasonal review dates in the calendar.
