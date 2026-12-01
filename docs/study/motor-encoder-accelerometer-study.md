# Feasibility study: external encoder + accelerometer for the Prog jig test

Status: read-only study. No code, docs, steering, config or build file was changed. Nothing was built.
Date of repo snapshot: working tree clean at study start (`git status --short` empty).

Evidence labels used throughout:

- **[V]** verified in the repo (file path and line or section given).
- **[I]** inferred from verified facts (reasoning shown or obvious).
- **[H]** needs a hardware check (bench, schematic, datasheet or runtime measurement).
- **[E]** external source (URL given). Vendor numbers marked "from memory" were not re-checked online.

---

## 0. Executive summary and recommendation

**Recommendation: DEFER the hardware commitment, DO a data-logging phase now.** Start with Phase 0 and Phase 1 of section 7 (no new Prog hardware, no S3, no change to the verdict). Decide on integration only after labelled data exists. Reasons in short:

1. **The idea is technically sound for gross and medium mechanical defects.** A second encoder on the motor shaft and one accelerometer can quantify things a human judges by eye and ear: stuck or slipping drive, rubbing, loose or worn gear, unbalance, speed ripple, long ramps, abnormal coast-down, bearing noise at high severity. They add repeatability and a numeric record. They cannot see electrical defects with no mechanical symptom, cosmetic defects, or anything that never loads the shaft (section 1.5).
2. **The jig today is weak in ways that cost nothing to improve.** The DUT encoder is seen only through the 9600-baud lockstep UART (about 20 to 40 samples/s [I], section 1.2). Several tests do not check the encoder at all (SP, the reverse run of Legero/Hibrida/Axis). Some response bytes are not decoded and may hold status or current data (section 1.3). Logging and exploiting those first is the cheapest gain and also supplies the baseline for judging the new sensors.
3. **The current ESP32-WROOM-32D is sufficient for a feature-based design, and probably not for raw-FFT-in-RAM with everything else running.** Flash is not a constraint (app uses 50.4 % of its OTA slot [V]). Free internal heap is unknown and must be measured [H]. Free GPIOs exist in the firmware (at least GPIO13, 14, 21, 22, 27, 35, 36, 39) but their routing on the PCB is not visible from the repo [H] (section 4).
4. **The S3 (N16R8) is not required for any phase of this study.** It helps with long raw captures, bigger FFTs and on-device ML later. The port is feasible (a new hardware revision, about 3 to 6 engineer-days of firmware plus a PCB respin) but it is a hardware change, not a drop-in (section 5).
5. **The decisive unknowns are not in the repo:** the motor type per family, shaft access, expected fault list, line cycle-time budget and cost ceiling (section 8.3). Phase 0 resolves them in days.
6. **Beating the human is a measurable claim, not an assumption.** It needs labelled units, seeded faults and a blind operator baseline. Rule-of-three sample sizes are in section 7 (about 300 good units to bound false rejects at 1 %, about 29 to 59 seeded units per fault class for 90 to 95 % detection claims).

Where the answer is "it depends": per-family verdicts are in section 1.6, per-motor-type analysis in section 1.7, and the family x motor matrix in section 1.8.

---

## 1. Question 1: viability and advantage

### 1.1 What the repo says about the product under test

- The Prog replaces the XMC1100 maintenance jig. It drives the central over UART2 (9600 8N1) with the jig protocol and reports PASS (status 2) or FAIL (status 3, short reason) on `/status` [V `docs/jiga-architecture.md` section 1 and 3].
- Families run today: Legero, Hibrida, Axis, SP (Pop framer, id `'J'`), Full Range, Connect, Facility, Facility Axis (Triflex framer, ids `'C'` and `'L'`). Cancela is a refused stub (J8) [V `docs/jiga-architecture.md` section 4.1 and 5].
- Nothing has been run against a real product; all of it is "implemented and host tested, not bench validated" [V `docs/jiga-architecture.md` status line, section 9].
- **Motor type, gearbox, shaft access, encoder resolution and encoder type are not stated anywhere in the repo.** A search of `docs/*.md`, `main/*`, steering and `docs/stingerProd.txt` for single-phase, three-phase, induction, BLDC, brushless, DC motor, inverter, VFD found nothing about the motors. The only hint is a legacy variable name `IsolaSensorModelosInversores` (it selects the polarity/command set) [V `docs/jiga-protocol.md` lines 123, 287, 311]. I treat that as a weak naming hint only [I].
- The nested jig firmware repo `docs/TesteProgManutencao/` named in the brief **does not exist on disk** in this checkout (`Get-ChildItem docs\TesteProgManutencao` fails) [V]. Everything about the original jig comes from the Portuguese study notes.
- The hardware PDFs are in `docs/sch/`, not `docs/`. `Novo Prog.pdf` is the selector board (XMC1100, 16x2 LCD, 5 tact keys, buzzer) [V, text extracted from the PDF]. `MA00476 - MODULO WIFI INFINITY S V1.3.pdf` is the Prog module schematic (3 sheets: power, ESP-WROOM-32D, Ethernet with ENC28J60). I could only extract partial text from it: the module pin list, net names `GPIO0`, `GPIO34`, `GPIO32`, `GPIO33`, `INT`, `MISO/MOSI/CLOCK/CS/RST`, `LTE_TX/LTE_RX`, `TXD/RXD/RTS/DTR` on programming headers JP1/JP2. Which module pin goes to which connector could not be traced from the text [H].

### 1.2 What the jig already measures

| Item | What the repo shows | Evidence |
|---|---|---|
| DUT encoder, Pop families | One byte (response byte `[9]`), wraps at 256. Used only as `A != B` after the forward motor-on hold. Reverse is never checked. | [V] `docs/jiga-protocol.md` 4.4; `docs/jiga-familia-pop-legero.md` "Falhas" |
| DUT encoder, Triflex | 16-bit, `raw[5]<<8 | raw[6]`. Four position windows (START, STOP, RETURN, END) on side A (counts up from about 0) or side B (down from 65535); 5 s stall watchdog on rows that command the motor; 10 s window timeout. | [V] `docs/jiga-architecture.md` sections 5 and 7 |
| Stroke length in counts | Forward stop window is 700 to 900 counts from start; the return window 500 to 600. Counts per motor revolution is **unknown** (note 7 in `docs/jiga-familia-full-range.md`). | [V] |
| Motion durations | `JIGA_MS_PER_U` = 5 ms, uncalibrated (J6). Legero/Hibrida/Axis: 12,600 U = 63 s plus margin (limit 73 s); forward 10 s and reverse 10 s of motor-on per cycle. SP: 30,450 U = 152 s (limit 162 s), with 1000 U rest rows. Triflex: 7 rows x 254 U = 1.27 s per row, about 27 s plus waits (limit 159 s). | [V] `docs/jiga-architecture.md` section 7; [I] arithmetic |
| DUT encoder sample rate | One request per accepted response (lockstep). 9600 baud = 960 B/s. Request 8 B + response 13 B (Pop) or 17/19 B (Triflex) = 21 to 27 B = about 22 to 28 ms on the wire alone, plus the central's processing time (unknown, J1/J3). | [V] frame sizes `docs/jiga-protocol.md` 4.3, 4.4; [I] about 20 to 40 samples/s |
| Timing quality of those samples | `now_ms()` is taken when the parser finishes the frame, and the task loop blocks up to one tick in `uart_read_bytes(..., 1)` with `CONFIG_FREERTOS_HZ=100` (10 ms tick). So timestamps carry up to about 10 ms jitter, and the central's own sampling instant is unknown. | [V] `main/jiga_link.c` `read_responses()`; `sdkconfig:1534` |
| Speed from the DUT encoder | Triflex travel of 700 to 900 counts in about 2.5 s (two rows) is about 300 counts/s [I]; one sample spans about 10 counts. A one-count quantisation is about 10 % of speed per sample. Speed ripple above a few Hz is invisible. | [I] |

### 1.3 Data the DUT may already send but the Prog ignores

- Triflex response bytes `[3]`, `[4]`, `[7]` to `[14]` are stored by the original jig as `StJiga0..3`, `AD_Tst_Cp`, `TxJiga` and "never used" [V `docs/jiga-protocol.md` 4.3]. Pop bytes `[3]`, `[6]` to `[8]`, `[10]` are also unread [V section 4.4]. **Open point:** whether any of them carries status flags, an ADC test value (`AD_Tst_Cp`, possibly motor current) or other motor data. Ask the central firmware team; it costs a question and a log line.
- The connect (master-mode) protocol `'H'` status reply carries failure bits including overcurrent, overheat, encoder failure, low and high voltage [V `docs/connect-protocol.md` A.2 lines 255 to 276]. It is "not implemented yet" in the Prog [V `.kiro/steering/product.md`], and the jig dialect and the connect dialect cannot share UART2 at the same time. It is another possible DUT-side source if it can be queried before or after a run.

### 1.4 What a second encoder adds beyond the DUT's own encoder

| Capability | Why the DUT encoder cannot do it | Second encoder (PCNT, kHz sampling) |
|---|---|---|
| Independent reference | Today a stuck or lying DUT encoder looks the same as a stuck motor (`ERRO ENCODER`/`encoder did not change` cannot tell them apart) [V `docs/jiga-familia-full-range.md` "Falhas"] | Counts the real shaft. Disagreement DUT vs. external flags a bad encoder or its wiring (a defect class by itself) |
| Missed or extra counts, direction errors | DUT reports a 16-bit or 8-bit counter only through a 25 to 40 Hz poll | Ratio of counts DUT:external over a stroke; direction reversals; glitches |
| Slip, coupling or backlash between motor and output | Depends on where the DUT encoder sits (open point: shaft, gearbox output, Hall pulses) | If the two encoders sit on different sides of a gear train, the difference shows lash and slip. If both are on the same shaft, only redundancy |
| Speed profile quality | 20 to 40 Hz, quantised, jittered | kHz timing, speed ripple per revolution, start-up time, ramp, steady speed, stop distance, coast-down, overshoot at reversal |
| Position repeatability | 8-bit or windowed 16-bit | Absolute counts at each stop, cycle-to-cycle spread, hysteresis between forward and reverse stops |
| Reference for order analysis | None | Shaft speed and angle make the accelerometer spectrum interpretable (order tracking, section 2) |

### 1.5 Common line defects and which sensor sees them

Typical defects on a gate/door-automation motor and gearbox assembly line (general engineering knowledge, **[I]**; the real list must come from the line, open point O2):

| Defect | Operator today (sight/sound/feel) | Encoder only | Accelerometer only | Both |
|---|---|---|---|---|
| Motor does not turn (open winding, no power, jammed) | Sees it. Already caught by the DUT encoder watchdog on most families | Yes (trivially) | Yes, but redundant | Yes |
| DUT encoder or Hall wiring fault, reversed or intermittent | Not visible if the motor turns | Yes, by DUT vs. external disagreement | No | Yes |
| Slow or weak motor (low torque, weak capacitor, low voltage, high friction) | Judges by feel/time, coarse | Yes (ramp time, steady speed, coast-down) | Partly (lower vibration amplitude, different spectrum) | Yes, best |
| Direction fault (wrong phase order, wrong polarity) | Sees it | Yes | No | Yes |
| Gear damage, chipped tooth, missing lubricant, foreign particle | Hears a rattle or grind when severe | Weak (speed ripple once per tooth/rev) | Yes: impacts, mesh harmonics, crest factor | Yes: order tracking separates per-rev events |
| Excess gear lash (backlash), loose coupling, loose gear on shaft | Feels play by hand only when not running; running: a knock | Yes if encoders straddle the lash (reversal dead-zone) | Yes (impact at reversal) | Yes |
| Rotor/gear imbalance, bent shaft | Feels vibration if large | Weak (1x speed ripple) | Yes (1x peak) | Yes |
| Misalignment or bad mounting of motor on gearbox | Feels/hears | No | Yes (2x harmonic, axial component) | Yes |
| Bearing defect (noise, early stage) | Hears only when advanced | No | Partly: needs a wide band and envelope analysis; difficult on slow small shafts | Better, via order tracking |
| Rubbing or tight spot at one shaft angle | Hears/feels intermittently | Yes (speed dip at a fixed angle) | Yes (periodic burst) | Yes, best (angle-locked) |
| Capacitor or start-winding fault (single-phase AC) | Notes slow or noisy start | Yes (start-up time, direction) | Yes (start transient, 2x line vibration) | Yes |
| Unbalanced phases / supply issue (three-phase) | Hard | Weak | Yes (2x line frequency and sidebands) | Yes |
| Cogging or commutation fault (BLDC), magnet loss | Hears a rough sound | Yes (torque ripple per electrical period) | Yes (commutation harmonics) | Yes |
| Overheating, insulation degradation, intermittent contact | No | No | No | **Not detectable** by these sensors alone |
| Control-board defects without mechanical symptom (sensors, displays, comms) | n/a | No | No | **Not detectable**; other tests cover them |
| Cosmetic, labelling, missing screws | Sees them | No | Sometimes (rattle) | Not the goal |

Where they beat a person: **repeatability and quantification** (same threshold every unit, every shift), objective ramp and speed numbers, and early or low-amplitude defects a tired operator would miss. Where a person still wins: unexpected defect types (a person notices "something is odd"), burning smell, visual damage. The honest framing for the line: the system should catch the *enumerated, seeded* fault classes better than the operator and not worse on anything else, while the operator keeps the final visual check [I].

### 1.6 Per-family section (all families the jig supports)

Common to every family: motor type is **not stated in the repo** (open point O1); detection thresholds need baselines from real units; the DUT is driven only by the commands in the tables, so every sensor window is tied to a known command row [V `docs/jiga-architecture.md` section 5].

| Family / model (test) | Framer and id | DUT encoder | Motion profile (from tables) | Motor type | Applicable sensors | Applicable methods | Verdict |
|---|---|---|---|---|---|---|---|
| **Agility Legero V2.3 to V2.6** (`JIGA_TEST_LEGERO`, CMD2=1) | Pop, `'J'` | 1 byte, wraps at 256; forward-only `A != B` check | 3 cycles. Each: config, rest, motor ON 2 x 1000 U, off, reverse 2 x 1000 U, off. Long steady runs (10 s forward, 10 s reverse) [V] | **Open (O1)** | Accelerometer: strong fit (long steady state). External encoder: fit if shaft access exists (O4) | RMS/peak/crest; band-energy vs. golden; order tracking with ext. encoder; reverse-leg check; DUT vs. ext. counts; ramp/coast-down | **Best candidate for a pilot**: long steady-state windows, simplest protocol, currently weakest check (reverse unverified) |
| **Agility Hibrida V1.4 to V1.7** (`JIGA_TEST_HIBRIDA_AXIS`, CMD2=0) | Pop, `'J'` | Same as Legero | Same table as Legero (CMD2 differs; J9) [V] | **Open (O1)** | Same as Legero | Same as Legero. Share profile per model, not per test | **Good candidate**, same rig as Legero. Re-baseline separately: the motor may differ (O1) |
| **Agility Axis V1.0 to V1.2** (same test as Hibrida; V1.2 assumed, J9) | Pop, `'J'` | Same | Same as Hibrida | **Open (O1)** | Same | Same | **Good candidate**, but V1.2 existence unconfirmed (J9); keep profiles keyed by model |
| **Agility SP V1.0 to V1.3** (`JIGA_TEST_SP`) | Pop, `'J'` | May not exist (J10a). The Prog never checks it; a dead motor can pass [V `docs/jiga-familia-agility-sp.md`] | 3 cycles of 10,100 U (50 s each at 5 ms/U): ON 2 x 1000 U, off 2 x 1000 U, rest, reverse 2 x 1000 U, off 2 x 1000 U. Long coast-down windows (5 s each row) [V] | **Open (O1)** | **Strongest case for a second encoder**: if the DUT has no encoder the external one is the only motion proof. Accelerometer also useful. | ext. encoder presence/speed/direction; coast-down curve; RMS/spectrum; reverse leg check | **High value, first priority**: currently no movement check at all. A pass today proves only protocol replies |
| **Triflex Full Range** (`JIGA_TEST_FULL_RANGE`, set 10, `'C'`) | Triflex, `'C'` | 16-bit, windows | 7 rows x 254 U (1.27 s each). Forward about 2.5 s to the STOP window; return 2.5 s; HIGHsp (0x10) speed rows. Steady state per row about 1 s [V/I] | **Open (O1)**; HIGHsp bit and "Inversores" naming hint at variable speed [I, weak] | Ext. encoder: strong (speed change per row, 16-bit DUT counts to compare). Accelerometer: usable, but windows are short (about 1 s: frequency resolution about 1 Hz at best) | Encoder-first: speed/ramp vs. golden envelope, stroke counts vs. windows, DUT vs. ext. ratio, stop repeatability. Accelerometer: RMS and band energy per row, impacts at reversal | **Candidate, encoder-first**; short windows limit spectral methods |
| **Triflex Connect** (`JIGA_TEST_CONNECT`, set 20, `'C'`) | Triflex, `'C'` | 16-bit, same windows | Same table as Facility (rows 0x04, 0x0C, 0x00, 0x10, 0x18, 0x00, 0x00). Set 20 not bench confirmed (J12); the product may stop answering on HIGHsp | **Open (O1)** | Same as Full Range | Same as Full Range. The commands are unvalidated; **do not baseline before J12 is resolved** | **Defer until J12 is settled on a real unit** |
| **Triflex Facility** (`JIGA_TEST_FACILITY`, set 20, `'L'`) | Triflex, `'L'` | 16-bit | As Connect. Row 4 is HIGHsp only, not counted as motor by the watchdog [V] | **Open (O1)** | Same as Full Range | Same | **Candidate**, after J13 (response id) is resolved |
| **Triflex Facility Axis** (same test; 19-byte response; pop-up text unconfirmed J13) | Triflex, `'L'` (response id may be `'P'`) | 16-bit | As Facility | **Open (O1)** | Same | Same | **Candidate**, after J13 |
| **Agility Cancela V1.3 to V1.6** | none | n/a | Not implemented (stub, J8) | **Open (O1)** | n/a | n/a | **Out of scope** until a jig test exists |

### 1.7 Motor types: analysis per type

The user states that centrals use one of three motor types: single-phase AC, BLDC, or three-phase induction. The repo does not map families to types (O1). The signatures below are general machine-condition-monitoring knowledge and need validation on the real motors; **[I]** unless a source is given. General vibration-severity framing: ISO 20816-1 covers vibration on rotating machines, but its zones are written for larger machines, so thresholds for small gate motors have to come from golden units, not from the standard [E https://www.iso.org/standard/63180.html].

| Aspect | Single-phase AC (capacitor/PSC induction or similar) | BLDC (Hall or sensorless, PWM drive) | Three-phase induction (typically via inverter/VFD) |
|---|---|---|---|
| Speed behaviour | Nearly fixed: slightly below synchronous (for example 4-pole at 60 Hz: 1800 rpm sync, about 1700 to 1750 loaded). Slip varies with voltage and load | Controlled by the central: ramps, speed steps | Controlled by VFD: ramps, speed steps (HIGHsp-like selector) |
| Electrical-frequency vibration | 2 x line frequency (120 Hz at 60 Hz, 100 Hz at 50 Hz) from magnetic force; strong when the capacitor, winding or rotor is faulty. Line frequency is in the Brazilian market 60 Hz [I, confirm with O6] | Commutation/electrical order (poles x speed); cogging torque ripple at slots x pole pairs per revolution (needs motor data); PWM carrier in the kHz range | Inverter carrier (about 2 to 16 kHz) with sidebands; 2 x output frequency; rotor-bar pass sidebands at 2 x slip x f |
| Typical fault modes | Weak or failed run/start capacitor (slow start, wrong direction, hum), shorted turns, rotor bar defect, bearing, thermal protector trip | Hall sensor failure or wrong order (stutter), magnet damage, phase imbalance, controller fault, bearing | Phase loss/imbalance (strong 2 x f), broken bars, bearing, VFD overcurrent/overheat, wrong parameters |
| Encoder signature | Start-up time and direction; speed ripple at 2 x line (slip-dependent); long coast-down | Torque ripple visible as speed ripple per electrical period; a bad Hall gives cyclic speed dips | Ramp shape follows the VFD profile; speed ripple at slip frequency; stall under overload |
| Accelerometer signature | Narrow peaks at 1 x shaft, 2 x line (120/100 Hz), gear mesh. Peaks drift a few percent with slip: search in a band, do not use a single bin | Broadband rising with speed; commutation harmonics scale with speed, so use order tracking; PWM above the usable band (should be filtered) | Components move with commanded frequency; order tracking against shaft speed is mandatory when the speed changes |
| Shaft access and encoder coupling | Often a through shaft or gearbox input; unknown | Often a small outrunner or inner-rotor in a sealed gear unit; shaft end usually not accessible [I, open O4] | Larger frame; motor shaft often accessible at the non-drive end [I, open O4] |
| EMI / noise on sensors | Mains switching (relay/triac), capacitor ringing; moderate | PWM edges, high dv/dt cables; moderate to high | Highest: inverter dv/dt, common-mode currents; use shielded cable, differential (RS-422) encoder, digital-output accelerometer, short sensor cable |
| Detection emphasis | Fixed-band energy at 1x, 2x line, mesh; start-up time; coast-down | Order-normalised features, speed-ripple per revolution, Hall consistency; DUT counts vs. ext. counts | Order tracking, sidebands around line/carrier, phase-imbalance features, ramp-profile envelope |
| Thresholds differ because | Speed is nearly constant, so absolute-frequency bands are fine; supply voltage must be recorded | Speed varies, so thresholds must be per speed or per order | Same as BLDC, plus supply and VFD parameters affect all of it |

Other points that apply to all three: the signal is measured at the **housing**, not the winding. The same defect gives different amplitudes with different fixture stiffness (section 6). The central may also give the motor a soft ramp or a brake; the SP test's long off-rows (1000 U) are useful for coast-down, a sensitive friction and inertia measure [V rows `docs/jiga-architecture.md` section 5; I].

### 1.8 Family x motor type matrix

"Not stated" means the repo does not say. No guess was made. The last column lists hints from the repo that only narrow the question.

| Family / model | Single-phase AC | BLDC | Three-phase induction | Repo-stated type | Hint in repo (weak, [I]) |
|---|---|---|---|---|---|
| Agility Legero | ? | ? | ? | Not stated | On/off/opposite commands only, no speed bit [V `docs/jiga-familia-pop-legero.md`]. Consistent with fixed-speed drive; not conclusive |
| Agility Hibrida | ? | ? | ? | Not stated | Same command set as Legero |
| Agility Axis | ? | ? | ? | Not stated | Same command set as Legero |
| Agility SP | ? | ? | ? | Not stated | May have no encoder at all (J10a) |
| Triflex Full Range | ? | ? | ? | Not stated | HIGHsp speed selector bit 0x10 [V]; legacy `IsolaSensorModelosInversores` naming |
| Triflex Connect | ? | ? | ? | Not stated | As Full Range; set 20 unconfirmed |
| Triflex Facility | ? | ? | ? | Not stated | As Full Range |
| Triflex Facility Axis | ? | ? | ? | Not stated | As Facility |
| Agility Cancela | ? | ? | ? | Not stated | No test (stub) |

---

## 2. Question 2: detection approaches

All thresholds below need baselines from real units; none can be set from the repo. The "FP/FN" column is the main risk for that method.

| # | Method | Sensor | Detects | Pros | Cons | FP risk | FN risk | Calibration / golden needs |
|---|---|---|---|---|---|---|---|---|
| M1 | Existing: DUT encoder windows and stall watchdog | DUT | Stuck, no pulse, gross mis-travel | Already built [V] | 25 to 40 Hz, blind outside windows; SP has none | Low | High for subtle defects | None |
| M2 | DUT counts vs. external counts (ratio, direction, missed counts) | Ext. encoder | Bad DUT encoder/wiring, slip, coupling | Simple, robust, small compute | Needs a defined mechanical relation between the two | Low if ratio tolerance learned | Low for gross defects | Learn ratio and tolerance per model |
| M3 | Speed/position profile vs. golden envelope (start-up time, ramp, steady speed, stop distance, coast-down) | Ext. encoder | Weak or slow motor, brake and friction problems, capacitor fault | Intuitive; also the nearest to what the operator judges ("expected movement") | Depends on supply voltage and temperature | Medium (voltage, temperature) | Medium | 30 to 100 good units per model; record supply voltage |
| M4 | Speed ripple per revolution and order spectrum of the speed signal | Ext. encoder (high PPR) | Rubbing, tight spots, cogging, bad Hall | Angle-locked, localises the fault | Needs enough counts per revolution (O5) | Low to medium | Medium | Golden order spectrum per model |
| M5 | Position repeatability, hysteresis at reversal (backlash) | Ext. (and DUT) encoder | Lash, loose coupling | Directly mechanical | Meaningful only if encoders straddle the lash (O4) | Low | Medium | Spread of good units |
| M6 | Broadband RMS, peak, crest factor, kurtosis, per command row | Accelerometer | Gross vibration, impacts | Easiest, cheap on CPU, integer-friendly | Sensitive to mounting and neighbouring machines; weak specificity | **High** (mount, ambient) | Medium | Per-fixture baseline; ambient run with motor off for subtraction |
| M7 | Band-energy vector (for example 16 to 32 log bands) vs. golden mean +/- k sigma (or Mahalanobis) | Accelerometer | Anything that changes the spectrum: gear, bearing, imbalance, looseness | Good discrimination; compact to store (about 32 values per row type) | Peak shifts with slip/speed; needs enough good units | Medium | Low to medium | 50+ good units per model; refresh on a golden unit each shift |
| M8 | Order tracking against shaft speed (resample or bin per shaft order) | Accelerometer + encoder | 1x imbalance, 2x misalignment, gear mesh, looseness harmonics; works with variable speed | Separates mechanical from electrical/line effects; best method for BLDC/VFD | Heaviest on CPU and RAM; needs a clean encoder | Low | Low | Per-model order table (teeth counts, pole pairs: open O1/O5) |
| M9 | Jerk and impact count (high-passed peaks above threshold, counted at reversal and at stops) | Accelerometer | Knocks, loose parts, gear lash | Very light; human-like "knock" detector | Threshold depends on mount | Medium | Medium | Golden counts per row |
| M10 | Envelope/demodulation for bearing faults | Accelerometer (wide band, >= 10 kHz useful) | Bearing defects at early stage | Standard in condition monitoring | Slow, small shafts and 5 to 60 s windows limit it; IIS3DWB 6 kHz band may not reach the resonance | Medium | High on small motors | Needs labelled bearing faults |
| M11 | Cross-comparison of both encoders and the accelerometer (sensor consistency) | Both | Sensor failures, loose sensors, fixture problems | Self-diagnoses the measurement system (cuts false rejects due to the fixture) | Extra logic | Low | n/a | Few |
| M12 | Learned baseline per family/model (z-score or Mahalanobis on a feature vector, or a small autoencoder later) | Any | Novel deviations without an explicit fault model | Handles unknown faults; needs only good units | Cannot name the fault; needs drift management | Medium | Medium | Hundreds of good units over batches, suppliers and shifts |

**Threshold storage.** A feature set per (model, row type) is small: for example 32 band energies + 8 scalar features as float or uint16, mean and sigma = about 320 to 640 B, so about 10 to 15 KB for every model and a few row types [I]. Where to put it matters:

- NVS is **only 20 KB** (`nvs` 0x5000 in `partitions.csv`) and already holds Wi-Fi credentials and counters [V `partitions.csv`]. Do not store profiles there.
- The `spiffs` partition (0x30000 = 192 KB at 0x3D0000) exists [V `partitions.csv`]. `preset_server.c` mentions spiffs/vfs; check its use before relying on it [H].
- The Stinger/preset path already fetches a file per run with a fallback order [V `docs/stinger-api-iniciar-status.md`, `docs/preset-api-spec.md`]. A **profile file fetched by model at run start** keeps firmware independent of data and avoids any NVS or partition change. The 2 KB scratchpad limit in `preset_server.c` (line 753 comment) would have to be respected or a separate buffer used [V/I].
- Adding a new NVS namespace does not by itself require an `NVS_SCHEMA_VERSION` bump according to the header comment, but `tech.md` says changing stored keys or layout needs one; settle this before any NVS use [V `main/nvs_schema.h`, `.kiro/steering/tech.md`].

---

## 3. Question 3: sensor options

### 3.1 Accelerometers

| Part family | Interface | Range | Bandwidth / ODR | Noise density | Comment for this use | Source |
|---|---|---|---|---|---|---|
| **ST IIS3DWB** (3-axis vibration sensor) | SPI | +/-2/4/8/16 g | Up to 6 kHz flat bandwidth, ODR 26.7 kHz; 3 KB FIFO; 2.1 to 3.6 V; LGA 2.5x3 | Down to 75 ug/rtHz (3-axis), 60 ug/rtHz (single axis) | **Preferred digital option**: built for vibration monitoring; FIFO decouples from the 10 ms tick; 3.3 V fits the ESP32 | [E https://www.st.com/en/mems-and-sensors/iis3dwb.html], [E https://www.st.com.cn/resource/en/datasheet/iis3dwb.pdf] |
| **Analog Devices ADXL1002** (single axis, analog) | Analog out | +/-50 g | 11 kHz (-3 dB) | 25 ug/rtHz | Excellent noise and bandwidth, but needs a good ADC and clean analog routing. The ESP32's internal ADC is not suited to this; an external ADC adds parts [I]. Single axis only | [E https://www.analog.com/en/products/adxl1002.html] |
| **ADI ADXL355 / ADXL356** | SPI/I2C (355), analog (356) | +/-2/4/8 g | ODR up to a few kHz | About 20 to 25 ug/rtHz class (from memory, verify) | Very low noise but a lower bandwidth than the IIS3DWB. Fine below 1 kHz (line harmonics, 1x/2x); poor for gear mesh and bearings | [E from memory; verify on analog.com] |
| **ST LIS2DW12, LIS3DH; ADI ADXL345** | I2C/SPI | +/-2 to 16 g | Up to about 1.6 to 3.2 kHz ODR | About 100 to 200 ug/rtHz class (from memory) | Cheap, easy; limited to the low band. Adequate for a first RMS and 1x/2x/line-frequency logger; inadequate for mesh and bearing [I] | [E from memory] |
| **Bosch BMI270, ST LSM6DSO, TDK ICM-42688** (IMUs) | I2C/SPI | +/-2 to 16 g | Up to about 1.6 to 6.4 kHz ODR (device dependent) | Higher than the vibration-class parts | Optional; also gives a gyro, not needed here | [E from memory] |
| **IEPE piezo accelerometer + DAQ** (laboratory reference) | BNC/IEPE | Up to hundreds of g | Tens of kHz | Very low | Not for the production jig. Use it in Phase 1 as ground truth to validate the cheap sensor | [E general] |

Cost class [I]: bare MEMS chip a few to about 20 USD; breakout or small PCB 15 to 60 USD; industrial MEMS module 100 to 400 USD; IEPE sensor plus DAQ in the thousands. Use the real quote for the final decision (O7).

**Mounting and coupling concerns on a line** [I]:

- Mount rigidly in the direction of interest, on a stiff point close to the bearing. A magnet, stud or clamp is much better than tape or a hand-held probe. Plastic housings damp the high band and make the reading depend on the exact point.
- Mounting repeatability is the main uncontrolled variable; see 6.2. Record the sensor position and torque in the jig drawing.
- Cable: digital SPI over 20 to 30 cm with shielded twisted cable is acceptable; longer runs call for RS-485 or a local sensor board (section 5.5). Analog sensors need shielding and a short run.
- Use three axes at the start. Many faults are directional; after Phase 1 data you can reduce to one axis and cut the data rate by two-thirds.

### 3.2 Encoders

| Option | Output | Resolution (typical) | Interface to ESP32 | Shaft coupling | Comment | Source |
|---|---|---|---|---|---|---|
| Incremental optical (for example Omron E6B2-CWZ6C class, Autonics E-series) | A/B/Z, open collector or push-pull 5 to 24 V | 100 to 2000 PPR | Level shift to 3.3 V, two PCNT inputs (A/B), Z optional | Flexible/bellows coupling on a shaft end of 6 to 8 mm typical | Rugged, cheap; coupling needs a shaft end and a bracket (O4) | [E general; vendor pages not re-checked] |
| Incremental capacitive/optical modular (CUI AMT10 series class) | A/B/Z, 5 V TTL, hollow bore | 48 to 4096 PPR | 5 V to 3.3 V level shift; PCNT | Press-on bore; easy on a round shaft end | Small; good for retrofit on a motor shaft end | [E general] |
| Magnetic absolute (ams OSRAM AS5047/AS5048 class: SPI, 12 to 14 bit; AS5600: I2C 12 bit) | SPI/I2C or A/B | 4096 to 16384 per rev | SPI3 or I2C; or A/B/Index on AS5047 | A diametric magnet on the shaft end, no coupling, air gap 1 to 3 mm | Easiest "contactless" retrofit when the shaft end is free; I2C is slow for speed ripple; use SPI or incremental output | [E general] |
| Friction/measuring wheel on an output shaft or gear | Any of the above | Depends on wheel | As above | Spring-loaded wheel on the rotating surface | Works without a shaft end but slips, so it is a poor reference. Use only if no other access (O4) | [E general] |
| Hall/magnet ring + sensor | A/B | 8 to 64 per rev | PCNT | Ring on the shaft | Low resolution; only for coarse checks | [E general] |

Quadrature decoding: the ESP32 PCNT peripheral decodes A/B into a signed counter in hardware with a glitch filter and 16-bit counter plus accumulation via watch points [E https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32s3/api-reference/peripherals/pcnt.html]. ESP32 has 8 PCNT units with 2 channels each, the S3 has 4 units [V `C:\esp\v5.4.4\esp-idf\components\soc\esp32\include\soc\soc_caps.h`, `...\esp32s3\...\soc_caps.h`]. A quadrature channel needs one unit with two channels, so even four is enough.

Count rate example [I]: a 1000 PPR encoder x4 decode = 4000 counts/rev; at 25 rev/s = 100 kcounts/s. This is easy for PCNT, and the 1 kHz sample of the counter gives 160 counts per sample, about 0.6 % speed resolution, against about 10 % from the DUT's own encoder via UART.

Cabling [I]: in noisy installations (inverter or PWM) prefer a differential line driver (RS-422/HTL class) and shielded twisted pair with the shield tied at one end, and a small input filter plus the PCNT glitch filter. 5 V encoders need a level shifter or a 3.3 V part; ESP32 GPIOs are not 5 V tolerant [E general].

---

## 4. Question 4: firmware integration on the current ESP32-WROOM-32D

### 4.1 Where it would hook

Existing structure [V `docs/jiga-architecture.md`, `main/jiga_link.c`]:

- `jiga_link` task (priority 12, stack 4096) owns UART2 during a run: it suspends the bridge, loops read, parse, `runner_poll`, send, and runs `send_stop()` on every exit, then `jiga_run_done(pass, reason)` sets `/status`.
- `jiga_out_t` exposes `state`, `reason`, `req` (cmd1/cmd2/id), `stop[]`, `cycle`. It does not expose a row index or phase name. `jiga_link` already logs each step change (`Step: ID= CMD1= CMD2= cycle`). A sensor module needs a "row/phase tag" to label its windows; adding one to `jiga_out_t` or using the `req` change as the event is an interface decision for implementation [V `main/jiga_run.h` lines 60 to 77].
- The `reason` buffer in `link_task` is `char reason[48]` [V `jiga_link.c`], so a new failure text must be 47 characters or fewer, or the buffer enlarged.

Proposed hook (design suggestion, nothing implemented) [I]:

1. A new pure-C module (`jiga_motion` or similar) holding the feature extraction and the compare-with-profile logic, host-testable in the same style as `jiga_pop/jiga_triflex` (the host test script `tests/run_host_tests.ps1`, 452 checks) [V].
2. A small ESP-IDF acquisition module: PCNT unit, SPI3 sensor driver, one task that drains the sensor FIFO, a `gptimer` or `esp_timer` tick that latches the PCNT counter with a microsecond timestamp.
3. `jiga_link` marks "row start/end" events from the stepper's command changes and calls start/stop of capture around the run, but never waits for the capture inside the lockstep loop. This keeps the UART2 timing logic untouched.
4. Verdict: the capture result produces an extra fail reason (for example `vibration out of profile`) through `jiga_run_done`, or only a note in `message[]` in shadow mode.
5. Admin API: a read-only `/admin/...` endpoint for the last run's features (for tuning), refused during a run like the other admin actions [V `.kiro/steering/tech.md`].
6. Log server (TCP 2323) already streams text; for raw capture in Phase 1 the same pattern (a dedicated TCP stream) can send binary data to a PC [V `main/log_server.c` exists; I].

### 4.2 Peripherals and pins

Current GPIO use found in code [V]:

| GPIO | Function | File |
|---|---|---|
| 0 | Boot/PROG switch (per schematic net names) | [V] MA00476 PDF |
| 1, 3 | UART0 console / programming header | [I] default console; schematic JP1 `TXD/RXD` |
| 4 | ENC28J60 INT | `ethernet_manager.c:21` |
| 5 | ENC28J60 CS | `ethernet_manager.c:19` |
| 16 | UART2 RX (central) | `selector_bridge.c:19` |
| 17 | UART2 TX (central) | `selector_bridge.c:18` |
| 18 | ENC28J60 SCLK | `ethernet_manager.c:16` |
| 19 | ENC28J60 MISO | `ethernet_manager.c:18` |
| 23 | ENC28J60 MOSI | `ethernet_manager.c:17` |
| 25 | UART1 TX (real selector) | `selector_bridge.c:21` |
| 26 | UART1 RX (real selector) | `selector_bridge.c:22` |
| 32 | ETH LED (active low) | `main.c:30` |
| 33 | Wi-Fi LED (active low) | `main.c:29` |
| 34 | OTA button (input only, no internal pull-up) | `ota_button.c:32, 570 to 582` |

Candidates **not used by the firmware**: GPIO13, 14, 21, 22, 27, and input-only 35, 36 (SENSOR_VP), 39 (SENSOR_VN). Avoid 2, 12, 15 (strapping) and 6 to 11 (flash) [E https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32/api-reference/peripherals/gpio.html, general ESP32 knowledge]. **Whether these pins are wired to connectors or other circuits on the PCB cannot be read from the repo [H]**; the schematic text shows the module pins (`IO13 ... IO39` appear) but not the net on each. A board check against the Altium sheet is needed before assigning anything.

Notes [V/I]:

- Ethernet is compiled disabled today (`ETHERNET_ENABLED 0`, `ethernet_manager.c:13`), yet the product and tech steering say both interfaces must work. Pins 4, 5, 18, 19, 23 therefore look free now but are **not free in the product definition**. A sensor SPI should not reuse them.
- ENC28J60 uses SPI host 2 (`CONFIG_EXAMPLE_ENC28J60_SPI_HOST 2`), through the GPIO matrix. The ESP32 has three SPI peripherals (SPI0/1 flash, SPI2, SPI3) [V soc_caps `SOC_SPI_PERIPH_NUM 3`], so the sensor can run on SPI3 with its own pins and CS, at 10 MHz or less, with no conflict [I].
- Needed pins: encoder A, B (and Z if used) on input-capable pins (35/36/39 are input-only and suit encoder inputs); sensor SPI: SCLK, MOSI, MISO, CS, plus an INT/FIFO-watermark pin: a total of about 8 to 9. Free-in-firmware pins number about 8 (13, 14, 21, 22, 27, 35, 36, 39) before strapping pins. **It fits only barely, and only if the routing allows**; a sensor board with its own MCU (5.5) removes this pressure.
- UARTs: UART0 console, UART1 selector, UART2 central: all three are in use [V]. No UART is free for a serial sensor board.
- ADC: the ESP32 ADC1 channels 36, 39, 32, 33, 34, 35 exist (ADC2 conflicts with Wi-Fi). Not recommended for vibration (noise, nonlinearity) [I].

### 4.3 FreeRTOS, cores, priorities, timing

- `CONFIG_FREERTOS_HZ=100` (10 ms tick) [V `sdkconfig:1534`]. Any task that must run every few ms cannot rely on `vTaskDelay`. Use the sensor FIFO watermark interrupt or a `gptimer`, with `ulTaskNotifyTake` in the task.
- Wi-Fi task is pinned to core 0 and BT Bluedroid is pinned to core 0; lwIP has no affinity [V `sdkconfig:1423, 474, 1777`]. Put the sensor drain task on **core 1**. `jiga_link` has no core affinity [V], priority 12, "above application tasks, below the Wi-Fi/lwIP system tasks".
- IIS3DWB FIFO (3 KB) fills in about 20 ms at full 3-axis 26.7 kHz [I from 160 KB/s: 3 axes x 2 B x 26.7 kHz]. The drain task must run at higher priority than httpd (about 5) and every worker, and the drain must not wait on a mutex held by Wi-Fi/TLS. Use a single-axis mode or a lower ODR to relax this.
- Cache stalls: flash writes (NVS, OTA) disable the cache and delay non-IRAM ISRs. OTA, format and reboot are already refused while a run is active [V `.kiro/steering/tech.md`]. Keep NVS writes out of the run window and use IRAM-safe ISR options (PCNT/SPI) only if a flash write can occur during capture [I].
- Wi-Fi interference: the ESP32 radio has no effect on SPI/PCNT signal integrity worth designing around, but the Wi-Fi/lwIP CPU load and the `preset_worker` TLS task (stack 12288) can delay the drain if scheduled on the same core [V `preset_server.c:1901`; I].
- CPU load: `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=160` [V sdkconfig:1299]. A 1024-point float FFT with the optimised ESP-DSP kernels is quoted around 10^5 cycles (about 1 ms at 160 MHz) in a user report [E https://github.com/espressif/esp-dsp/issues/13]; the official benchmark table is at [E https://docs.espressif.com/projects/esp-dsp/en/latest/esp32/esp-dsp-benchmarks.html]. Even 10x worse is irrelevant against 60 s runs. The expensive part is the data movement and the Wi-Fi coexistence, not the FFT.

### 4.4 Flash and RAM budget (current module)

Numbers read from the existing build output (`build\prog_wifi.bin`, `prog_wifi.elf` size sections via the toolchain's `size`; no rebuild) and `partitions.csv` [V]:

| Resource | Capacity | Current use | Free | Evidence |
|---|---|---|---|---|
| Flash, whole chip | 4 MB (`ESPTOOLPY_FLASHSIZE_4MB`) | Partition table ends at 0x400000 (all used) | none unallocated | [V] `sdkconfig:378`, `partitions.csv` |
| OTA slot (app0 and app1, each) | 0x1E0000 = 1,966,080 B | `prog_wifi.bin` 991,648 B = 50.4 % | 974,432 B (about 951 KiB) | [V] |
| Flash text / rodata in the image | n/a | `.flash.text` 686,952 B, `.flash.rodata` 217,004 B | n/a | [V] `size -A` |
| IRAM | 128 KB region | `.iram0.text` 63,647 B + vectors 1,027 B (about 50 %) | about 63 KB | [V; capacity [I]] |
| Static DRAM | about 180 to 200 KB static region [I] | `.dram0.data` 22,612 B + `.dram0.bss` 31,248 B = 53,860 B | n/a | [V] |
| Runtime heap | unknown | unknown | unknown | **[H]** read `heap_caps_get_free_size` and `heap_caps_get_largest_free_block` at idle and during a TLS worker run |
| NVS | 0x5000 = 20 KB | unknown | small | [V `partitions.csv`] |
| spiffs partition | 0x30000 = 192 KB | usage unclear | up to 192 KB | [V; check] |

Planned additions (estimates [I], to be replaced by measurements):

| Item | Flash | RAM | Notes |
|---|---|---|---|
| Phase 1 logger: PCNT + SPI3 driver + TCP binary stream | 10 to 25 KB | 8 to 16 KB (ring buffers and one task stack of about 3 to 4 KB) | Streaming raw data to a PC avoids big buffers |
| Feature extraction (RMS/peak/crest/kurtosis, 32 band energies by Goertzel or a 512-point FFT, order bins) | 15 to 50 KB with ESP-DSP kernels | 4 to 12 KB working set (a 512-point float FFT = 4 KB data + 2 KB table) | Welch-style streaming keeps buffers small |
| Raw 3-axis x 4096 samples int16 for an offline window | n/a | 24 KB | Only for debug captures |
| Profile store (per model and row) | none if fetched | 1 to 2 KB cache | See section 2 |
| **Total for the feature-based design** | **25 to 75 KB** | **15 to 40 KB** | |

**Verdict on the current module:**

- **Flash: sufficient.** Even 100 KB of new code uses about 10 % of the free slot space. The OTA slot limit of 1.875 MB is the one to watch, not the chip.
- **RAM: probably sufficient for the feature-based design, unproven.** The static footprint is small, but BT is enabled in `sdkconfig` (`CONFIG_BT_ENABLED=y`, Bluedroid, controller enabled) while no source in `main/` calls any `esp_bt_*` or `ble_*` API [V sdkconfig:463 to 478; grep of `main/*.c` found no BT calls]. On the original ESP32, enabling BT reserves DRAM for the controller unless it is released [I, needs confirmation]. If unused, calling the BT-memory release function early in `app_main` (or disabling BT in defaults) might free tens of KB [H]. That is a separate change to evaluate with a heap measurement, not part of this study.
- **CPU: sufficient** (section 4.3). Dual core, FPU, and a 160 MHz clock.
- **Pins: sufficient only if the PCB routes the candidate GPIOs to a connector** [H]. Otherwise a sensor board with its own MCU is the safer option.
- **Evidence level:** flash and static RAM numbers are measured from existing artefacts [V]. Heap, PCB routing and runtime jitter are unmeasured [H].

---

## 5. Question 5: hardware upgrade evaluation (ESP32-S3-WROOM-1 N16R8)

### 5.1 Pin compatibility table

N16R8 = 16 MB quad flash + 8 MB **octal** PSRAM. On octal-PSRAM modules GPIO33 to GPIO37 are used internally and GPIO26 to GPIO32 are the in-package flash/PSRAM lines [E https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32s3/api-reference/peripherals/gpio.html, https://dev.to/dibyaprakash_pradhan/esp32-s3-wroom-1-n16r8-pinout-the-pins-you-cant-use-and-why-1fh2, https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html]. Strapping pins: GPIO0, 3, 45, 46. GPIO19/20 are USB D-/D+ (usable only if USB-JTAG is given up). GPIO22 to GPIO25 do not exist on the S3 [E ESP32-S3 datasheet, from the IDF GPIO page listing]. Verify against the module datasheet before layout [H]: https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf (a PDF; the fetch tool could not read it).

| Current GPIO (ESP32) | Function | S3-WROOM-1 N16R8 status | Action |
|---|---|---|---|
| 0 | Boot / PROG switch | Strapping pin, same role (boot mode) | Compatible |
| 1 / 3 | UART0 console (programming header) | GPIO1 free; GPIO3 strapping (JTAG source). S3 UART0 default is GPIO43/44 (module pins TXD0/RXD0) | Move console/header to TXD0/RXD0 (43/44) |
| 4 | ENC28J60 INT | Normal GPIO | Compatible |
| 5 | ENC28J60 CS | Normal GPIO | Compatible |
| 16 | UART2 RX (central) | Normal GPIO | Compatible (GPIO matrix) |
| 17 | UART2 TX (central) | Normal GPIO | Compatible |
| 18 | ENC28J60 SCLK | Normal GPIO | Compatible |
| 19 | ENC28J60 MISO | USB D- by default | Avoid; remap MISO |
| 23 | ENC28J60 MOSI | **Does not exist** on S3 | Remap |
| 25 | UART1 TX (selector) | **Does not exist** on S3 | Remap |
| 26 | UART1 RX (selector) | In-package flash/PSRAM line, unusable | Remap |
| 32 | ETH LED | In-package flash/PSRAM line, unusable | Remap |
| 33 | Wi-Fi LED | Octal flash/PSRAM line on R8, unusable | Remap |
| 34 | OTA button (input only) | Octal flash/PSRAM line on R8, unusable | Remap |
| 13, 14, 21, 22, 27, 35, 36, 39 (free candidates) | Not used by firmware | 13, 14, 21 fine; 22 does not exist; 27 flash; 35 and 36 octal PSRAM, unusable; 39 is an ESP32-only input | Use GPIO1, 2, 6 to 15, 38 to 42, 47, 48 on the S3 |

Count: 7 of 14 used functions need a new pin (23, 25, 26, 32, 33, 34, and the 19 MISO choice), and the console moves. The S3 offers about 25 or more safe pins (GPIO1, 2, 4 to 18, 21, 38 to 42, 47, 48), so the pin budget is **easier** than on the ESP32 [I count from the cited pin list]. The WROOM-32D (38 pads) and the WROOM-1 (41 pads) share a 18 x 25.5 mm class footprint but not a pinout, so the PCB must be redone [I; E general]. [H]: confirm module dimensions and pad map.

### 5.2 Peripheral availability

| Need | ESP32 | ESP32-S3 | Source |
|---|---|---|---|
| UARTs | 3 | 3 | [V soc_caps `SOC_UART_NUM`] |
| SPI (general) | SPI2, SPI3 | SPI2, SPI3 | [V `SOC_SPI_PERIPH_NUM 3`] |
| PCNT units x channels | 8 x 2 | 4 x 2 | [V soc_caps] |
| CPU cores | 2 | 2 | [V] |
| ADC sample ceiling constant | 2 MHz | 83.3 kHz | [V soc_caps `SOC_ADC_SAMPLE_FREQ_THRES_HIGH`] |
| Vector/DSP instructions | none | yes (SIMD extension) | [E https://docs.espressif.com/projects/esp-dsp/en/latest/esp32/esp-dsp-benchmarks.html]; a user report claims about 10x on FFT [E https://github.com/42io/esp32_kws/issues/2] (anecdotal) |
| Classic Bluetooth | yes | no (BLE only) | [E general]; irrelevant, since the code uses no BT |
| Native USB | no | yes | [E general] |

### 5.3 Port effort (firmware side)

Verified starting point: `sdkconfig.defaults.esp32s3` already exists but only sets `CONFIG_IDF_TARGET="esp32s3"`, BT and BLE flags [V]. The current `sdkconfig` and `build/` are for esp32 [V `sdkconfig:248`, `build\config.env`].

| Item | What changes | Effort / risk |
|---|---|---|
| IDF target and sdkconfig | `set-target esp32s3`, regenerate; PSRAM octal 80 MHz, 16 MB flash, CPU frequency, FreeRTOS config reviewed (keep HZ=100 or raise) | 0.5 d, low |
| Partition table | New table for 16 MB: bigger OTA slots and a larger NVS; partitions.csv is shared today; keep a separate S3 file | 0.5 d, low. **No fielded-unit migration**: the S3 is new hardware |
| Pin remap | 7 definitions across `ethernet_manager.c`, `selector_bridge.c`, `main.c`, `ota_button.c` (the LED defines are duplicated in `main.c` and `ota_button.c`) | 0.5 to 1 d, low |
| ENC28J60 vendored driver | `esp_eth_mac_enc28j60.c` uses the generic `spi_device_*` API and a GPIO interrupt [I from the driver layout]; the 3 local patches are in generic MAC code. Needs a build and a bench test on the S3 (SPI2 host exists, 20 MHz via GPIO matrix) | 1 to 2 d + bench time, **medium** (it is currently compiled-out in the firmware, `ETHERNET_ENABLED 0`, so Ethernet has had little recent test [V]) |
| OTA, `esp_encrypted_img`, `esp_https_ota` | Image header carries a chip id, so ESP32 and S3 images are not interchangeable [I, verify]. `HW_VERSION` (2) in `device_info.h` is checked against the manifest `"hw"` field, so an S3 build would use a new `HW_VERSION` and a separate manifest/image [V `main/device_info.h:7`, `ota_button.c:290 to 302`] | 1 d, low. Gives a built-in guard against flashing the wrong image |
| Managed components | `dependencies.lock` is per target; resolve again; `esp_encrypted_img ^2.7.1` supports the S3 [E general, verify] | 0.5 d |
| NVS schema | New hardware starts with empty NVS; `NVS_SCHEMA_VERSION` stays 1 [V `nvs_schema.h`] | none |
| Bluetooth | Bluedroid is enabled but unused [V]; drop it on the S3 | 0.5 d |
| Re-validation | Wi-Fi, Ethernet, OTA + rollback, boot-loop protection, UART bridge timing, httpd | 3 to 5 d |
| **Firmware total** | | **about 3 to 6 engineer-days + 3 to 5 days of validation** [I] |
| **Hardware** | New PCB (module, pinout, 16-bit-safe level of connectors, new BOM); firmware and field processes for a new HW revision | 2 to 6 weeks calendar [I] |

### 5.4 Verdict and which features need the S3

- **Feasibility: high. Effort: low to moderate for firmware, moderate for the board (the S3 needs a new revision, not a drop-in).**
- **Needs the S3:** none of the features in this study *needs* it. Phases 0 to 3 run on the ESP32.
- **Benefits from the S3:** (1) long raw captures in PSRAM (8 MB holds about 25 s of 3-axis 16-bit at 26.7 kHz; a 60 to 150 s run does not fit anyway, so streaming remains), (2) larger or multiple FFTs and order tracking with vector instructions, (3) on-device anomaly models (autoencoder, small classifier) if Phase 2 shows the simple features are not enough, (4) 16 MB flash for profile data, (5) native USB for local logging. None of these is proven necessary [I].
- The S3 does not solve the sensor wiring, fixturing or calibration problems of section 6.

### 5.5 Alternatives the data supports

| Option | Description | Pros | Cons |
|---|---|---|---|
| **A. External sensor node with its own MCU** (for example an RP2040/STM32/ESP32-S3-mini board with IIS3DWB + encoder inputs, local feature extraction) | Sensor board next to the motor; talks to the Prog over the network, RS-485, or a spare I/O, plus one trigger line | Short sensor cables; no change to the Prog PCB or its OTA image; no pin and heap pressure on the Prog; reusable across jigs and Prog revisions; own timing | Second firmware and OTA, second connector and power, time sync to the Prog's step events, extra cost |
| **B. PC/edge analysis** (Prog streams raw data to a service) | Capture on a small DAQ/board, analyse in Python | Fastest for Phase 1 and 2; no firmware limits | Needs a network and a PC at the line; not a final design |
| **C. Add current sensing** (clamp or shunt on the motor supply) | Measures motor current/power | Often the best single indicator for load, capacitor and phase faults in AC motors [I]; no mechanical mounting | Different safety isolation concerns (mains); not asked for; separate study |
| **D. Use the DUT's own data** (section 1.3, the unused response bytes and the `'H'` status) | Decode what the central already measures | No hardware at all | Depends on the central firmware team |

---

## 6. Question 6: production-line reality

### 6.1 Calibration and drift

- Every threshold is relative to a **fixture + sensor + motor** combination. Plan a **golden unit** (a known-good product) run at the start of each shift and after any fixture change, with its features logged; a drift alarm flags a sensor or fixture problem before it causes false rejects. This is also a sanity check for the measuring system itself (M11) [I].
- Sensor sensitivity in MEMS parts is stable (the IIS3DWB brochure stresses stable sensitivity over temperature and shock [E https://www.st.com.cn/resource/en/datasheet/iis3dwb.pdf]) but the coupling to the housing is not.
- Record supply voltage (single-phase AC and VFD-fed motors change speed and torque with it) and ambient temperature with every run.

### 6.2 Mounting repeatability and fixturing

- Repeatability of the sensor position, contact force and surface is the largest risk. Use a **fixed bracket on the jig** rather than an operator placing a sensor by hand, with a defined clamp force. A gauge R&R study (7.4) must include remounting [I].
- The DUT is a complete product (a central driving a motor), probably clamped on a jig plate. How and where the motor is accessible, whether the central or the motor is on the jig, and whether the jig supports a shaft-end encoder are all **open** (O3, O4).
- Encoder: a bracket with a flexible coupling needs a reachable shaft end and repeatable alignment; misalignment injects once-per-rev vibration into the accelerometer. A magnetic encoder with a magnet on the shaft end removes the coupling but needs the shaft end and an air gap tolerance [I].

### 6.3 Cycle time

- Sensors run **in parallel** with the existing test, so the added test time is about zero (the motion already takes 27 s to 150 s [V section 1.2]). The extra time is **mounting and unmounting** (operator or an automatic clamp) and the golden-unit check, estimated at seconds if fixtured, minutes if manual [I]. The cycle-time budget of the line is unknown (O3).
- The Triflex windows of about 1 s steady-state per row limit spectral resolution to about 1 Hz and make order tracking noisier than on the Pop families (long 5 s rows) [I].

### 6.4 Environmental noise from neighbouring machines

- Floor vibration from presses, compressors and forklifts couples into the jig and the accelerometer. Mitigation: bench on an isolated table, a reference accelerometer reading on the jig base (subtract or reject runs with ambient events), a "quiet check" before the run, and repeat-on-ambient-spike logic [I].
- Electrical noise: inverter and PWM edges couple into the encoder cable and the accelerometer SPI. Shielded twisted pair, short runs, differential encoder drivers, a ground strategy and proper connectors (section 3.2) [I].
- Wi-Fi and the line's other radio traffic do not affect a wired sensor.

### 6.5 Operator workflow

- Today the operator watches and listens during the run. Realistic target: the operator mounts or confirms the product on the fixture, starts the run (the Stinger posts `/iniciar`), and sees PASS/FAIL with a short reason. The operator remains responsible for visual inspection. Shadow mode first: the operator's call decides, the system's call is logged and compared (7.5).
- Decide how an automatic FAIL by the sensors is overridden, or not; treat as a process rule [O8].

### 6.6 Wiring, connectors, lifetime

- A Prog-mounted sensor needs a new connector on the PCB (or a modification) and cables across the jig; these are the fatigue points on a line (cables, connectors, accelerometer mounting stud). Plan strain relief, locking connectors, spare sensors, a periodic self-test (IIS3DWB has a built-in self-test [E datasheet]) and a keyed connector. Industrial MEMS lifetime is long compared with cable and connector life [I].
- Mains-powered DUTs: sensors and the Prog share a ground reference with a product under mains; consider isolation for the encoder and sensor cables if the DUT chassis can be live (safety review) [I].

### 6.7 Cost class versus value

- Sensor BOM for a digital MEMS plus an incremental encoder with bracket and cable: roughly a few tens to a couple of hundred USD per jig [I]; the mechanical fixture and the engineering time dominate. The value depends on the cost of an escape (a field return) and the operator's current miss rate, both unknown (O7, O9).

### 6.8 How the verdict and the Stinger contract carry the data

- Current contract: `/status` returns `{"id","status","message":[...]}` where status 2 = PASS and 3 = FAIL, and a failed run puts `jig test failed: <reason>` in `message` [V `docs/stinger-api-iniciar-status.md` lines 107 to 141; `docs/jiga-architecture.md` section 3].
- `message` holds at most `PRESET_MAX_MSGS` = 4 strings of `PRESET_MSG_LEN` = 160 characters [V `preset_server.c:61, 62`]. Notes already exist: a note for an unlisted produto is added next to the run and the run goes on [V `docs/jiga-architecture.md` 3.3].
- **Smallest-change option:** keep status 2/3 and put a short reason in `message` (for example `jig test failed: vibration above profile (row 3)`), and a numeric summary in a note. No change to the JSON shape or the ADVPL consumer.
- **A new optional field** (for example a `motion` object) would be a contract change; how tolerant the Stinger's ADVPL parser is of unknown fields is not documented (open O10).
- Detailed numbers for tuning: read-only admin endpoint or the log server, not the `/status` payload.
- Shadow mode: results only in notes/logs; the verdict is untouched.
- **Impacts on fielded units:** none unless (a) the NVS keys or layout change (check against `NVS_SCHEMA_VERSION`; storage of profiles is better as fetched files, see section 2), (b) `partitions.csv` changes (flag first: fielded units, and OTA slot sizes) [V `.kiro/steering/tech.md`], or (c) the added code grows the image beyond the OTA slot (not close: 50 % used). Adding sensors is a hardware revision for any new connector; older units cannot gain it without rework [I]. A new `HW_VERSION` keeps OTA from crossing boards [V].

---

## 7. Question 7: validation plan

### 7.1 Principles

- Compare the system to the **operator** on the same units, blind, with a ground truth the operator does not control (lab inspection, dismantling, or an expert panel).
- Metrics: detection rate (sensitivity) per fault class, false-reject rate on good units, escape rate, repeatability and reproducibility (gauge R&R), and agreement (Cohen's kappa) between operators and system.
- Sample sizes by the rule of three (zero failures in n tests bounds the failure rate at about 3/n with 95 % confidence): false-reject <= 1 % needs about 300 good units without a false reject; detection >= 90 % needs 29 seeded units per class without a miss; >= 95 % needs 59 [I, standard statistics]. Accept some misses with larger n instead.

### 7.2 Phased path with effort

Effort is rough person-days of engineering excluding purchase lead time and line downtime [I].

| Phase | Goal | Work | Output / gate | Effort |
|---|---|---|---|---|
| **0. Scoping** | Close the open points | Interview the line, list the fault types and counts, list motor type, shaft access, gearbox, supply, cycle time, cost; ask the central team about the unused response bytes and `'H'` status; calibrate `JIGA_MS_PER_U` (J6) if not done | Fault list, motor map (fills section 1.8), go/no-go for Phase 1 | 3 to 5 d |
| **0.5 (optional, no new hardware)** | Use what the DUT already sends | Log every DUT response (timestamped) per run; add the missing reverse check and an SP movement criterion only if the owner asks (separate task); analyse the unused bytes | Baseline of how much the DUT encoder already reveals | 3 to 6 d |
| **1. Data logging only** | Collect labelled data with no effect on the verdict | Build a **portable logger** (lab DAQ with IEPE as a reference + the candidate MEMS + the encoder, or a dev board streaming to a PC); collect >= 300 good units across batches/shifts/suppliers, seeded faults (>= 10 types x 10 to 30 units), operator verdicts recorded blind; log supply voltage and temperature | Labelled dataset (raw + DUT log + operator verdict) | 10 to 20 d engineering, 3 to 5 weeks calendar |
| **2. Offline analysis** | Decide what works | Feature selection (M2 to M9), ROC per fault class, threshold and baseline design, gauge R&R: 10 units x 3 operators/remounts x 3 repeats, ambient-noise tests, comparison with the operator | Report with detection rate, false-reject, R&R, and a go/no-go for integration. Choice of ESP32, S3 or sensor node | 10 to 15 d |
| **3. Shadow integration** | Run the algorithm on the Prog without effect | Implement capture + features + profile fetch (4.1), host tests, results in notes/log only; measure heap, jitter, CPU and Wi-Fi/Ethernet behaviour on real runs | Shadow results vs. operator for >= 2 weeks of production | 15 to 25 d |
| **4. Pilot** | Let the verdict act on one line | Enable fail reasons for the validated classes only; define the override process; monitor drift with the golden unit | Metrics in production; sign-off | 5 to 10 d + monitoring |
| **5. Hardware decision** | S3 or sensor node | Only if Phase 2/3 show a RAM or pin shortfall | Decision | 3 to 6 d firmware + PCB lead time |

### 7.3 Seeded-fault library (proposal, to refine with the line fault list O2)

Reduced lubrication; gear with a damaged or missing tooth; extra backlash (shim or worn gear); loose set screw/coupling; deliberate unbalance (a clip-on mass); rubbing (inserted shim); worn bearing (a known-bad bearing); weak or wrong capacitor value (single-phase AC); reversed or swapped phase (three-phase); a disabled Hall sensor (BLDC); mounting torque off-nominal; encoder wire intermittent. Each fault at two severities, so the detection threshold versus severity (the operator's threshold) can be compared [I].

### 7.4 Gauge R&R style repeatability

Same unit remeasured (a) without touching, (b) after remount by the same operator, (c) by different operators, (d) on a second jig. Report the spread of each feature as a fraction of the good-unit spread and the good-vs-fault separation (a feature is usable if the measurement variance is much smaller than the separation between good and faulty units) [I].

### 7.5 Operator baseline

Record the operator's PASS/FAIL and optional free-text reason per unit; blind a subset to a second operator; compute operator-vs-operator agreement and the operator's sensitivity on the seeded set. The claim "outperform the operator" means: higher detection rate at an equal or lower false-reject rate on the agreed fault list, with the confidence from 7.1.

---

## 8. Question 8: risks, open questions, recommendation

### 8.1 Risk table

| # | Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|---|
| R1 | Motor type, shaft access or mechanics make the external encoder impractical on some families | High | High | Phase 0; use accelerometer-only or DUT-data methods for those families |
| R2 | Mounting repeatability swamps defect signals (false rejects) | High | High | Fixed bracket, golden unit per shift, R&R study, relative features |
| R3 | Too few seeded and real faults to prove a gain over the operator | Medium | High | Phase 1 plan with sample sizes (7.1); defer integration |
| R4 | Heap or pins insufficient on the ESP32 module | Medium | Medium | Measure heap (4.4); sensor node (5.5); S3 only if proven |
| R5 | Added load disturbs the jig protocol timing on UART2 (jiga_link) | Low to medium | High | Core 1 for acquisition, no waits inside the lockstep loop, regression runs of the 452 host checks plus bench runs |
| R6 | Wi-Fi/Ethernet or OTA behaviour regresses | Low to medium | High | Shadow mode first; refuse OTA during runs (already so) |
| R7 | Jig protocol itself is not bench validated (J1 to J13) so the motor timing and commands may change | High | Medium | Resolve J6, J11 to J13 before baselining; profile keyed by firmware/model version |
| R8 | EMI from inverter/PWM corrupts sensors | Medium | Medium | Shielded cable, differential encoder, digital accelerometer, short cables |
| R9 | Stinger/ADVPL contract change breaks the ERP | Low | High | Use status 2/3 and `message` only; no new field without a test with the Stinger team |
| R10 | Profile data placement forces an NVS or partition change (fielded units erased/affected) | Medium | High | Fetch profiles per run; avoid NVS and partitions.csv changes |
| R11 | Sensor, cable, connector wear on the line | Medium | Medium | Strain relief, spares, periodic self-test, golden check |
| R12 | Operator trust or process pushback | Medium | Medium | Shadow mode; transparent reason texts; override rule |
| R13 | Safety of mains-powered DUT and sensor grounding | Low | High | Isolation review before connecting sensors |
| R14 | Cost exceeds value (low escape rate today) | Medium | Medium | Quantify escapes first (O9); defer if the operator miss rate is low |
| R15 | S3 port is mistaken for a drop-in and costs the PCB schedule | Medium | Medium | Treat as a new HW revision with a new `HW_VERSION` |

### 8.2 Final recommendation

**DEFER the integration and the S3, DO Phase 0 and Phase 1 now.**

- **Do** (cheap, reversible): scoping, DUT data logging (0.5), and a portable data-collection rig (Phase 1) with the operator baseline. This answers whether a second encoder and an accelerometer beat the human before anything is committed to the Prog's PCB or firmware.
- **Defer:** on-Prog integration (Phase 3), any hardware revision, and the S3.
- **Drop** only if Phase 0 shows no shaft access on most families, a negligible miss rate today, or a cost the line will not accept.
- **Conditions that would change the verdict:**
  - Towards DO integration: Phase 2 shows the target detection rate and false-reject with confidence from 7.1 on the main fault classes; the ESP32 heap measurement leaves at least 40 KB largest-block free; the PCB has routable pins or a sensor node is accepted.
  - Towards the S3: heap or fragmentation fails on the ESP32, or on-device ML is needed, or the board is already due for a respin.
  - Towards the sensor node (5.5 option A): pins not routable, EMI problems, or several jigs sharing one design.
  - Towards DROP: no shaft access, motor types dominated by faults these sensors do not see (electrical/thermal), or no cost approval.

### 8.3 Open points (not stated in the repo; do not assume)

| # | Open point |
|---|---|
| O1 | Exact motor type per family and model (single-phase AC, BLDC, three-phase induction), power, pole count, gearbox ratio and tooth counts |
| O2 | Expected fault list from the user's line, with counts or escape history |
| O3 | Line speed and cycle-time budget (how many seconds are available for mounting and measuring) |
| O4 | Shaft access per family: can an encoder couple to the motor shaft, on which side, and where is the DUT's own encoder relative to the gearbox |
| O5 | DUT encoder resolution (counts per motor revolution) and type (optical, Hall, magnetic) per family; whether SP has an encoder (J10a) |
| O6 | Mains supply (voltage, 50 or 60 Hz), and whether the VFD or PWM carrier frequencies are known |
| O7 | Accepted cost per jig for sensors and fixturing |
| O8 | Who mounts the sensors (operator, fixture, maintenance), and the override policy for an automatic FAIL |
| O9 | Operator's current miss rate and the cost of a field return |
| O10 | Whether the Stinger (ADVPL) tolerates new fields in `/status` |
| O11 | Meaning of the unused response bytes and whether the `'H'` status can be read in a jig session (central firmware team) |
| O12 | PCB routing of the spare GPIOs; heap headroom at runtime; actual use of the `spiffs` partition |
| O13 | Existing `JIGA_MS_PER_U` calibration (J6) and bench validation of the jig tables (J1 to J13) |

### 8.4 Next recommended step

Hold a short Phase 0 session with the line and the central firmware team to fill O1 to O6 and O11, and measure free heap and the largest free block on a running unit (O12). Only then choose the Phase 1 rig (lab DAQ plus IIS3DWB-class sensor plus an incremental or magnetic encoder) and order parts.

---

## Appendix A: sources used

- Espressif ESP-IDF v5.4.4, ESP32-S3 GPIO: https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32s3/api-reference/peripherals/gpio.html
- Espressif ESP-IDF v5.4.4, PCNT: https://docs.espressif.com/projects/esp-idf/en/v5.4.4/esp32s3/api-reference/peripherals/pcnt.html
- Espressif hardware design guidelines, ESP32-S3 schematic checklist: https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html
- ESP32-S3-WROOM-1 N16R8 usable pins (third party): https://dev.to/dibyaprakash_pradhan/esp32-s3-wroom-1-n16r8-pinout-the-pins-you-cant-use-and-why-1fh2
- Espressif ESP-DSP benchmarks: https://docs.espressif.com/projects/esp-dsp/en/latest/esp32/esp-dsp-benchmarks.html
- esp-dsp FFT cycle count report: https://github.com/espressif/esp-dsp/issues/13 and S3 FFT speed report: https://github.com/42io/esp32_kws/issues/2 (anecdotal)
- ST IIS3DWB: https://www.st.com/en/mems-and-sensors/iis3dwb.html and datasheet https://www.st.com.cn/resource/en/datasheet/iis3dwb.pdf
- Analog Devices ADXL1001/ADXL1002: https://www.analog.com/en/products/adxl1002.html
- ISO 20816-1: https://www.iso.org/standard/63180.html
- Repo files read: `.kiro/steering/*.md`, `docs/jiga-architecture.md`, `docs/jiga-protocol.md` (frames and sections 3 to 5), all `docs/jiga-familia-*.md`, `docs/connect-protocol.md` (appendix A), `docs/open-questions.md` (J rows), `docs/stinger-api-iniciar-status.md`, `main/jiga_link.c`, `main/jiga_run.h`, `main/jiga_triflex.h`, `main/ethernet_manager.c`, `main/main.c`, `main/ota_button.c`, `main/selector_bridge.c`, `main/CMakeLists.txt`, `main/nvs_schema.h`, `main/device_info.h`, `partitions.csv`, `sdkconfig*`, `build/` artefacts (`flasher_args.json`, `prog_wifi.elf` section sizes), `docs/sch/*.pdf` (partial text extraction).
- Not available: nested repo `docs/TesteProgManutencao/` (absent), the module datasheet PDF (fetch tool cannot read PDFs), vendor pages for some sensors and encoders (timeouts), the Altium net-level routing.
