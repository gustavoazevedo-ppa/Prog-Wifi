# Addendum: PPA motor families, fault modes and EOL test practice

Addendum to `.agents/tasks/motor-encoder-accelerometer-study.md` (the "previous study"). The previous study is not edited.
Mode: read-only research. No repo file was changed; only this file was written. Web data was fetched on **2026-11-30**.
PDF manuals were downloaded to `%TEMP%` (outside the repo), text-extracted locally and deleted afterwards.

Evidence labels (same idea as the previous study):

- **[V Sn]** verified in an external source. `Sn` is resolved to a full URL in the source list (section 7). The family table in 1.2 also prints URLs inline.
- **[I]** inferred from verified facts (reasoning shown).
- **[U]** unverified or needs confirmation (user, PPA engineering, or the bench).

Fetched web content is treated as data. Nothing in it was executed or followed as an instruction.

---

## 0. Executive summary

**Company confirmed.** The jig families are PPA products. The model names in `main/jiga_models.c` ("Agility Legero/Híbrida/SP", "Triflex Full Range/Connect/Facility") match PPA's own central pages. The manuals name the manufacturer as Motoppar da Amazônia Indústria e Comércio de Eletrônicos Ltda (brand PPA) [V S1, S2, S3]. The PPA "PROG" programmer is the product the Prog's name and the jig protocol relate to [V S3, S6].

**Main finding: the motor type per family is now largely known from PPA's own pages and manuals.** PPA sorts its products by "technology", and each technology is defined by motor type [V S7]:

| PPA technology | Motor (PPA's wording) | Central that drives it | Jig family |
|---|---|---|---|
| Mono, SP, Legero | Single-phase AC induction (capacitor motor) | Agility Híbrida (Mono), Agility SP, Agility Legero | Agility Legero, Hibrida, SP; Axis probably (see 1.2) |
| Jetflex | Three-phase AC induction with frequency inverter | Triflex Full Range, Facility, Connect, V2 | Triflex Full Range, Connect, Facility, Facility Axis |
| Jetflex Brushless, 24V | Three-phase brushless DC (up to 4500 rpm); 24 V brushless DC | Triflex IA (inverter for brushless), Triflex Connect 24V | No jig family is named for it in the repo. Possibly Axis or a Connect variant [U] |

**What changed versus the previous study** (details in section 4):

1. **O1 (motor type per family) is mostly answered.** All eight families were "Open". Now: Legero, Hibrida and SP are single-phase AC [V]. Full Range, Facility and Connect are three-phase induction behind an inverter [V]. Axis and Facility Axis are unverified. BLDC exists in PPA's range but not clearly in the jig families.
2. **O4/O5 (shaft access and DUT encoder) are partly answered, and the answer weakens the second external shaft encoder.** In the induction (Jetflex) products the encoder is two sensors (A and B, quadrature) **inside the reduction gearbox** [V S1, S2]. The Agility centrals show EA/EB encoder LEDs as well [V S4]. So the DUT already has a two-channel encoder, and the motor shaft sits inside a sealed gear housing. A second encoder "on the motor shaft" is mechanically unlikely for most families [I]. The previous study treated the second encoder as the main idea, with shaft access open.
3. **New cheaper option not in the previous study: read the DUT's own A/B encoder lines and the mains current at the fixture.** The Prog currently sees the DUT encoder only through the 9600-baud lockstep UART (about 20 to 40 samples/s). The A/B lines are available on the encoder cable to the central [V S1 section 2.4]. Tapping them with PCNT gives kHz-rate encoder data without opening the gearbox [I, electrical levels U]. Mains current and power at the fixture outlet covers capacitor, winding and drag faults on the single-phase families [I].
4. **Accelerometer-first for single-phase AC is strengthened.** Rotor speed is nearly fixed (3480 rpm = 58 Hz for Legero, 1740 rpm = 29 Hz for Mono) [V S9]. Windows are long (10 s forward and reverse in the Legero jig table, from the repo). The dominant electrical line is 2 x mains (120 Hz at 60 Hz) [V S28, S29].
5. **The fault list is now a proposal, not a blank.** Section 2 gives a ranked seed list of 20 faults from PPA manuals, complaints and the literature, each marked as detectable by encoder, accelerometer, both, current, or neither. Line likelihood is my inference. **The real line fault list is still needed** (section 5).
6. **Revised recommendation:** keep "DEFER integration, DO data logging now", but split it. DO now: accelerometer plus mains-current data logging on the single-phase Agility families (Legero first, SP second, because SP may have no usable encoder). DEFER: any on-Prog integration and the S3. DROP as a first choice: an external shaft encoder, unless PPA confirms an accessible shaft. Reasons in section 4.5.

**Caveats that matter for decisions:**

- PPA's spec pages contain obvious copy errors (for example "Dz Cube Jetflex Brushless" shows single-phase, 3480 rpm, capacitor values). Rows from those pages are marked low confidence.
- Gear type (worm, spur or helical) and tooth counts are **not stated** on public pages. Gear-mesh frequencies can only be given as formulas plus the total ratio (section 4).
- No public PPA document lists assembly-line faults. The fault list comes from manuals (service tables), consumer complaints and general literature.

---

## 1. Task 1: PPA families, models and motors

### 1.1 How PPA structures the range

- PPA "technologies" and the product lines under them [V S7]:
  - **Mono**: single-phase AC induction. Lowest cost, moderate flow.
  - **SP**: single-phase AC with an "optimised reduction set", faster than Mono.
  - **Legero**: single-phase AC with "high rotation", the fastest single-phase option.
  - **Jetflex**: three-phase AC induction with a frequency inverter ("fastest operators in the world", high flow).
  - **Jetflex Brushless**: a three-phase brushless DC motor with "AI" that adapts to equipment conditions.
  - **24V**: brushless DC 24 V, battery capable. **DC 24V**: brushed or generic DC 24 V (Linea Duo, Linea Slim).
- Central boards by technology [V S8]:
  - Mono: Agility Euro, **Agility Híbrida**, Agility Levare, Agility Top GT, Agility Pop Freio, Agility Plus, Dupla 5T. All "for single-phase induction motor".
  - SP: **Agility SP**. Legero: **Agility Legero**.
  - Jetflex: Triflex IA (inverter for **brushless**), Triflex V2, **Triflex Connect**, Triflex Connect Ind, **Triflex Facility**, **Triflex Full Range**, Triflex Connect 24V (24 V, 130 W motor, battery).
- **Axis:** PPA announced "Levante Axis" (tilt-gate operator, opening from 2 s, left or right mounting, dual-motor possible, digital limit) with Mono and Jetflex variants [V S10, S9]. The public page hides the specification table. No "Agility Axis" or "Facility Axis" central page was found. The mapping of Axis to a motor type is **[U]**.
- Cancela (barrier) products exist: Barrier Jetflex Brushless (200 and 600 variants), BC1, K10, KD2 [V S9, S7]. Their spec tables were empty on the pages. The jig stub refuses them anyway.

### 1.2 Family-to-motor table (jig families)

Confidence: **H** = PPA primary document or product page states it; **M** = stated for the technology but the exact central-to-motor pairing is inferred; **L** = inferred or conflicting.

| Jig family (repo) | PPA central | Motor type | Source URL | Conf. | Notes |
|---|---|---|---|---|---|
| Agility Legero (V2.3 to V2.6) | Agility Legero (Legero tech) | **Single-phase AC induction, 2-pole, 3480 rpm** at 60 Hz, start capacitor 35 uF at 127 V / 15 uF at 220 V (BV Potenza Legero) | https://www.ppa.com.br/brasil/technologies/legero ; https://ppa.com.br/brasil/products/automatizadores-basculantes/bv-potenza/bv-potenza-legero ; manual https://media.ppa.com.br/files/P31059_-_MANUAL_CENTRAL_AGILITY_LEGERO_-_REV7_SITE-1_1707929442647.pdf | **H** | Manual shows a motor-capacitor connection and EA/EB encoder LEDs [V S4]. Central supply 90-240 V auto, 12 V 450 mA source [V S8]. |
| Agility Híbrida (V1.4 to V1.7) | Agility Híbrida (Mono tech) | **Single-phase AC induction**, 1740 rpm class (4-pole) | https://www.ppa.com.br/brasil/products/centrais-de-comando/mono/agility-hibrida ; manual https://media.ppa.com.br/files/P32227-MANUAL-DE-INSTRUCOES-AGILITY-HIBRIDA-REV3_1790945851479.pdf | **H** for motor type; **M** for 1740 rpm | Central page: "for single-phase induction motor". Manual: motor start capacitor connector; jumpers pick motor model, fast/slow, heavy/light, DZ (sliding) / BV (tilt); end of travel analog, hybrid or digital (encoder) [V S3]. Newer Hibrida motors might also be Legero-class [U]. |
| Agility Axis (V1.0 to V1.2) | Not found as a PPA central. "Axis" is a PPA technology name in "Levante Axis" | Not stated. Levante Axis Mono exists (single-phase), Levante Axis Jetflex exists | https://www.ppa.com.br/brasil/news/geral/ppa-lanca-levante-axis-novo-automatizador-para-portoes-basculantes-focado-em-velocidade-versatilidade-e-eficiencia-de-instalacao ; https://ppa.com.br/brasil/products/automatizadores-basculantes/levante-axis/levante-axis-mono | **L** | The jig groups Axis with Hibrida. Single-phase is the likeliest [I]. Ask PPA. |
| Agility SP (V1.0 to V1.3) | Agility SP (SP tech) | **Single-phase AC induction** (SP tech) | https://www.ppa.com.br/brasil/technologies/sp ; https://www.ppa.com.br/brasil/products/centrais-de-comando/sp/agility-sp | **H** for type | PPA's Agility SP page repeats the Legero bullet list and links the Legero manual (P31059) [V S8]. The SP motors listed: DZ Stark SP 3480 rpm, limit "Analógico" [V S9]. BV Levante SP Mono 1740 rpm, "Híbrido"; BV Penta Condominium SP Mono 1740 rpm, "Analógico" [V S9]. **Several SP variants have only an analog (reed and timer) limit, so no encoder** [V S9]. This supports the repo's J10a doubt. |
| Triflex Full Range | Triflex Fullrange | **Three-phase AC induction behind a frequency inverter** (127 / 220 V auto, 50/60 Hz) | https://media.ppa.com.br/files/P30906_Manual_Triflex_Full_Range_REV10_1770756146901.pdf ; https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-fullrange-1 | **H** | Manual: "Conexão do motor de indução", three wires, order irrelevant [V S1]. Output frequency gates 60 to 200 Hz, barrier 20 to 80 Hz; ramp 10 to 50 Hz (gates), 4 to 20 Hz (barriers) [V S1]. |
| Triflex Connect | Triflex Connect (also Connect Ind, Connect 24V, Connect Brushless) | Standard Connect: inverter for **AC induction motors** [V S8]. Connect Brushless and Connect 24V also exist | https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-connect ; https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-connect-24v ; https://pt.scribd.com/document/445051412/MANUAL-TRIFLEX-CONNECT-BRUSHLESS-Rev-0-pdf (snippet only) | **M** | Which Connect variants the user's line builds is **[U]**. The jig's pop-up name "TRIFLEX CONNECT" does not say. |
| Triflex Facility | Triflex Facility | **Three-phase AC induction behind an inverter** | https://media.ppa.com.br/files/P04902_Central_TriflexFacility_REV5_1762797271370.pdf ; https://www.ppa.com.br/brasil/products/centrais-de-comando/jetflex/triflex-facility | **H** | Manual: "can operate on all PPA gate operators with induction motors"; "Reed Digital" encoder [V S2]. |
| Triflex Facility Axis | None found | Not stated | n/a | **L** | Assume as Facility [I]. Ask. |
| Agility Cancela | Stub in the repo | PPA barrier lines exist, specs hidden | https://www.ppa.com.br/brasil/products/cancelas-automaticas | **L** | Out of scope. |

The user's statement that centrals use "single-phase AC, BLDC or three-phase induction" matches PPA's range: Mono/SP/Legero, Jetflex Brushless/24V, Jetflex [V S7]. In the jig families the BLDC case is not identified [U].

### 1.3 Motor and gearbox data from PPA operator pages (representative models)

All from PPA product spec pages (fetched 2026-11-30). Pattern: `https://www.ppa.com.br/brasil/products/<category>/<family>/<product>` [V S9]. "Speed" is PPA's open/close time at 1.4 m (tilt) or 3 m (sliding). The gearbox type is **not stated** on these pages.

| Product | Motor | Rated rpm | Reduction | Max gate | Cycles/h | Open time | Limit switch | Capacitor |
|---|---|---|---|---|---|---|---|---|
| BV Potenza Legero (tilt) | Single-phase, 60 Hz | 3480 | 1:30 | 350 kg | 50 | 8.5 s | Digital or hybrid | 35 uF (127 V) / 15 uF (220 V) |
| BV Levante Legero | Single-phase | 3480 | 1:30 | 300 kg | 30 | 8 s | Digital or hybrid | 35 / 15 uF |
| BV Penta Condominium Legero | Single-phase | 3480 | 1:30 | 400 kg | 70 | 8.5 s | Digital or hybrid | 40 / 15 uF |
| BV Levante Mono | Single-phase | 1740 | 1:26 | 200 kg | 20 | 16.5 s | Analog | 25 / 12 uF |
| BV Levante SP Mono | Single-phase | 1740 | 2:30 | 250 kg | 30 | 9.5 s | Hybrid | 25 / 12 uF |
| BV Penta Condominium Mono | Single-phase | 1740 | 1:30 | 400 kg | 70 | 19 s | Analog or digital | 25 / 12 uF |
| BV Levante Jetflex | **Three-phase**, max 200 Hz | 5800 max | 2:30 | 350 kg | 40 | 3 s | Hybrid | none |
| BV Penta Jetflex | Three-phase, max 200 Hz | 5800 max | 2:30 | 450 kg | 80 | 3 s | Hybrid | none |
| BV Penta Jetflex Brushless | Labelled "Trifásico" (three-phase brushless) | 4500 max | 2:30 | 450 kg | 110 "intenso" | 4 s | Hybrid | none |
| BV Portale Jetflex Brushless (chain drive) | **Brushless DC** | 4500 max | 1:30 | 500 kg | 60 "intenso" | 4 s | Hybrid | none |
| DZ Stark Legero (sliding) | Single-phase | 3480 | 1:30 | 350-500 kg class | 20 | 8.5 s | Analog / digital / hybrid | not shown |
| DZ Stark Mono / Home Mono | Single-phase | 1740 | 1:23 | 400-600 kg class | n/a | n/a | Analog / digital / hybrid | not shown |
| DZ Stark Jetflex | Three-phase | 5800 | 1:30 | n/a | n/a | n/a | Digital or hybrid | none |
| DZ Cube Jetflex | Three-phase | 5800 | 1:23 | n/a | n/a | n/a | Hybrid | none |
| DZ Ind Jetflex Brushless | Brushless DC | 4500 max | 1:40 | n/a | n/a | n/a | Hybrid | none |
| DZ Hub R Jetflex IA | "Trifásico Brushless" | 4500 | 1:30 | n/a | n/a | n/a | Digital or hybrid | none |
| Pivo SK Jetflex (swing) | Three-phase | 5800 max | 1:31 | 175 kg leaf | 30 | 3 s per 90 deg | Hybrid | none |
| Pivo SK Mono | Single-phase | 1740 | 1:31 | 125 kg leaf | n/a | n/a | Analog | 20 / 8 uF |
| BV Torsion Lux Jetflex (garage door) | Three-phase | 5800 max | **1:800** | 450 kg | 70 | 4 s | Hybrid | none (bronze wheel) |

Data points that matter for the signatures:

- **Rated speeds fit standard pole counts** [I]: 3480 rpm is a 2-pole motor at 60 Hz (sync 3600, slip 3.3 %). 1740 rpm is 4-pole (sync 1800, slip 3.3 %). Jetflex 5800 rpm at 200 Hz is consistent with 4-pole (sync 6000, slip 3.3 %). Brushless 4500 rpm max: pole count **[U]**.
- **Tilt operators use a nylon (or nylon with metal core) wheel and a screw spindle** ("Coroa: Nylon", spindle 1/2" or 5/8", pitch 60 to 62 mm, 5 starts) [V S9]. The sliding DZ line lists steel pinions Z14/Z18 and internal wheels Z22/Z23 as spare parts [V S37], plus friction discs, fans (ventoinha), stators, armatures and bearings [V S37]. So the **final stage is a gear set with a plastic or metal wheel, and the intermediate stages are not documented** [U].
- **Duty is low.** Cycles per hour are 20 to 110. A defect that appears only after thousands of cycles will not show at the line; assembly defects will.
- **The encoder is inside the gearbox.** "Inside the reduction box of the operator there are sensors that give direction and position" [V S1 section 2.4, S2 section 2.4]. Two sensors, shown by LEDs ENCA/ENCB, are tested by moving the operator by hand [V S1 section 11]. PPA calls it a patented "Reed Digital" encoder [V S1]. Resolution: not stated. The Full Range default "start-speed zone" is **4 encoder pulses** [V S1], and the repo's Triflex jig stroke window is 700 to 900 counts [repo, from the previous study]. Counts per motor revolution remain **[U]**.
- **The central already measures current.** Power-stage trip at overcurrent or short circuit: "SN" LED flashes every 0.1 s; the stage re-arms after 10 s; motor current must stay under 3 A RMS average and 5 A RMS peak (max 2 s); "check stator resistance" is the PPA service step [V S1 section 12.2 and troubleshooting table, S2 section 11.2]. The PROG shows the encoder-based travel and "the frequency in Hz the central is applying to the induction motor in real time" [V S2 section 12]. Whether the jig UART exposes the same values is **[U]** (question Q1 in section 5).

### 1.4 Central-side features relevant to motor behaviour

- Agility (single-phase) centrals: electronic clutch ("Força"), electronic **brake** ("Freio", 8 levels), ramp and ramp torque (8 levels), start-up memorisation of travel by reed or encoder, jumpers for motor model, fast/slow, heavy/light, DZ/BV [V S3, S4].
- Triflex (inverter) centrals: speed set in Hz (gates 60 to 200 Hz), ramp speed 10 to 50 Hz, start speed 20 to 100 Hz, force 20 to 100 %, ABS deceleration, anti-crush by current sensing (obstacle on closing reverses; on opening stops), no-break standby, Wi-Fi/Connect modules via the PROG connector [V S1].
- Anti-crush in these centrals is a convenience, not a safety function: the manual states photocells remain mandatory [V S1 section 10].

---

## 2. Task 2: failure modes, fault codes and a seed fault list

### 2.1 What the sources say

**PPA manuals (primary):**

- Inverter centrals: overcurrent or short circuit in the motor gives a fast-flashing "SN" LED and the motor stops; probable cause "motor with problems"; action "check stator resistance and motor current" [V S1, S2]. Wrong travel memory makes the gate brake before the stop or hit it; fix is to erase the stored travel [V S1].
- Encoder: test by connecting and watching ENCA and ENCB LEDs while moving the operator [V S1, S6, S39]. A gate can run with encoder alone or encoder plus reed, never reed alone [V S1].
- Agility: EA/EB LEDs signal the encoder A and B; FCF/FCA the limit reeds [V S3, S4].
- **No PPA document found lists mechanical failure modes** (gear wear, bearing, clutch) or numeric fault codes beyond the LED blink patterns. They are not published [U].

**Field and technician sources (secondary, lower confidence):**

- Consumer complaint on a high-flow sliding operator: noise, first diagnosis "bearing and oil seal (retentor)", then "friction set, reducer pulley and iron wheel (coroa de ferro)", then "shaft, iron wheel, bearings and oil", then oil leak and noise again [V S11a]. Another: a pivot operator with "one motor with a locked bearing, one with a burnt stator" [V S11b, snippet only]. Others report gate "very slow while closing" after one month on a DZ Stark 600 [V S11c, snippet only] and recurring defects on DZ Stark Legero [V S11d, S11e, snippets only]. These are consumer complaints, not statistics.
- Technician and repair blogs: weak capacitor (hum, slow start, stop mid-travel), worn gear or rack, heavy gate, lack of lubrication [V S12, S40 snippets]. One article is written by a relay maker and carries commercial bias; it still gives the standard elimination order: mechanics, capacitor, supply, command, power relays [V S12].
- Control-board side: relay contacts that wear or weld, particularly on reversing single-phase motors [V S12]. This is a board fault, not a motor-assembly fault.

### 2.2 Seed fault list (proposal to confirm with the user)

Ranking logic **[I]**: *line* likelihood = how likely the fault is created or left undetected during assembly of a motor/gear assembly (my judgement from process knowledge, no PPA data); *field* likelihood = how often the sources above report it after install. H/M/L. "Enc" = DUT encoder via UART (today, about 20 to 40 samples/s) or a kHz tap of the A/B lines; "Acc" = accelerometer; "I" = mains current or power at the fixture.

| # | Fault | Types affected | Evidence | Line | Field | Detectable by | Conf. |
|---|---|---|---|---|---|---|---|
| 1 | Start/run **capacitor** wrong value, missing or weak | Single-phase only (Mono, SP, Legero) | Capacitor value is a spec per model (for example 35/15 uF) [V S9]; field suspect #1 [V S12] | **H** (wrong part or wiring) | H | **I best** (start current, PF); Enc (slow or no start, wrong direction); Acc partial (2 x mains and start transient) | M |
| 2 | Gear train **lubrication** missing, wrong amount, or oil seal (retentor) leak | All | Complaint cites oil seal and oil leak [V S11a]; blogs cite lack of lubrication [V S40] | **H** | H | Acc (broadband and mesh harmonics); I (drag current); Enc weak (coast-down time) | M |
| 3 | **Encoder A/B fault**: channel missing, swapped, noisy, wrong magnet gap | Families with an encoder | PPA tests it via LEDs [V S1]; the repo jig already treats a stalled encoder as a fail | **H** | M | Enc (tap A/B, check phase order and count vs rotation); Acc no | M |
| 4 | **Gear tooth damage**: chip, burr, foreign particle, bad wheel (nylon or iron) | All | Iron wheel replaced in a complaint [V S11a]; worm-wheel wear shows in vibration [V S31]; gear tooth defects visible as sidebands at EOL [V S13] | M | **H** | **Acc**; Enc weak; I weak | M |
| 5 | **Loose or misaligned parts**: screws, gear on shaft, motor-to-gearbox fit, cover rattle | All | General practice [I] | M | M | Acc (1 x, 2 x, impacts at reversal); Enc if lash at reversal | L |
| 6 | **Bearing** defect or damage during assembly (motor or gearbox) | All | "Locked bearing", "bearing and seal" [V S11a, S11b] | M | **H** | Acc (high-frequency band and envelope; hard on slow shafts); I weak | M |
| 7 | **Motor does not turn / jams** (winding open, seized gear, dragging rotor) | All | "Motor does not move, gear jam" [V S11a]; trivial for the jig's existing stall watchdog | M | M | Enc (already seen); I; Acc redundant | H |
| 8 | **Winding fault**: shorted turns, high resistance, burnt stator | All | Burnt stator seen in a field case [V S11b]; PPA step "check stator resistance" [V S1, S2] | M | M-H | **I** and resistance/Hi-pot (electrical EOL, not vibration); Acc partial (2 x line sidebands); Enc weak | M |
| 9 | **Rotor or fan unbalance**, fan rubbing its cover (the DZ parts list includes fan and fan cover) | All (esp. 3480 rpm) | Parts list [V S37]; unbalance is a standard cause [V S26] | M | L | **Acc** (1 x at 58 Hz or 29 Hz); Enc weak | M |
| 10 | **Friction clutch** (friction set) wrong preload, slips or sticks | DZ sliding operators | Replaced in a complaint [V S11a] | M | M | Slip needs encoders on both sides of the clutch; Acc (stick-slip bursts) partial; I (torque limit) | L |
| 11 | **Excess backlash / play** at the output stage | All | General practice; PPA "Folga" settings exist for gate-to-stop gap only [V S1] | M | M | Enc (dead-zone at reversal, needs two encoders or output encoder); Acc (impacts at reversal) | L |
| 12 | **Hall sensor fault or wrong sequence** | BLDC only | Position-sensor faults give torque ripple and abrupt braking [V S33]; Hall misalignment detectable by harmonic analysis [V S34] | M | M | Enc (Hall tap); I (ripple); Acc partial | M |
| 13 | **Cogging or magnet defect** | BLDC only | Cogging excitation is at harmonics of LCM(poles, slots) [V S32] | M | L | Acc; speed ripple (Enc); I | M |
| 14 | **Brake** (electronic "Freio") not working or too weak | Agility centrals | Brake adjustment exists [V S3] | L | L | Enc (coast-down or stop distance); central-side | L |
| 15 | **Phase imbalance / wiring** error (three-phase) | Jetflex | PPA says order is irrelevant on the central [V S1]; imbalance still raises 2 x line vibration [V S28] | L | L | I; Acc (2 x output frequency) | L |
| 16 | **Limit reed or magnet** misplaced | Hybrid or analog limit | Reed LEDs RDA/RDF exist [V S1] | M | M | Neither (functional jig step) | M |
| 17 | **Central board faults**: relay contacts, power stage trip, EEPROM | Boards | SN LED codes [V S1]; relays wear [V S12] | L | **H** | Neither (board test, not motor assembly) | M |
| 18 | **Connector or cable** intermittent | All | General [I] | M | M | I and Enc intermittent counts; Acc no | L |
| 19 | **Overheating or thermal protector** issues | All | General [I] | L | M | Neither (needs a long run and a thermal sensor) | L |
| 20 | **Wrong model/variant fitted** (wrong gear ratio, wrong capacitor for 127 vs 220 V) | All | Many near-identical variants on PPA's site (1:23 vs 1:30; 3480 vs 1740 rpm) [V S9] | M | L | Enc (speed vs expected); I; Acc (frequency of 1 x) | M |

**Reading the table:** the faults most likely created on the line (1, 2, 3, 4, 5, 6) split roughly into electrical-with-symptom (1, 3, 8), lubrication or assembly (2, 5) and mechanical wear or damage (4, 6, 9). **Mains current catches 1, 7, 8, 18 and 20 better than either requested sensor** [I]. The accelerometer is the main tool for 2, 4, 5, 6, 9 [I]. Items 16, 17, 19 are neither.

This list **replaces the missing fault list of the previous study only as a proposal**. It needs the user's real scrap and rework data (question Q2).

---

## 3. Task 3: how comparable manufacturers and the literature test small gearmotors at EOL

### 3.1 Practice and published numbers

- **Structure-borne noise and vibration at EOL is standard for gear drives.** Siemens describes 100 % NVH EOL for transmissions, steering components and electric motors. It states that an accelerometer is usually simpler to run than a microphone, and that noise can often be replaced by vibration [V S13]. The article also shows that **overall levels barely separated faulty from good units** in a 150-unit set; third-octave bands, order spectra, envelope spectra and sideband-energy metrics did [V S13].
- **Order analysis needs a tacho or encoder.** Siemens: angle-synchronous resampling uses the encoder pulse train, and the pulse-time resolution matters. Typical 100 to 500 kHz sampling of the tacho signal is not enough for fast rotation; 20 MHz or more is recommended [V S13]. For a slow gate motor, this is not demanding; for a 58 Hz rotor with a 100 ppr encoder (5.8 kHz pulse rate) a normal MCU timer is enough [I].
- **Statistical limits.** Siemens (Simcenter Anovis) and the BMW/Fraunhofer DAGA paper describe limits derived from the production distribution, with automatic drift adaptation, because hard limits need detailed knowledge of the bench and unit [V S13, S15]. SOLO (motor controllers) says the same: limits come from a measured healthy population, set a few sigma inside the spread, never looser than the customer spec [V S16].
- **Typical EOL parameter set** for a production motor (SOLO example): no-load current, phase resistance, back-EMF constant, torque at a set point, cogging or smoothness (current ripple), Hall or encoder order, temperature rise; run fast functional checks first; match the cycle to takt (they cite 4 s of test behind 12 s of clamping) [V S16].
- **Geared-motor acoustic EOL (closest published case).** A research group built an acoustic EOL test for a 50 Hz, three-phase, 1375 rpm, 90 W induction motor with a two-stage helical gear (ratio 10). A 64-MEMS microphone array at 50 kHz, 2^18 samples per direction (about 5.24 s), both rotation directions, started after nominal speed. Gear fault impulses lie in about 800 to 5100 Hz; features from a log-envelope spectrum plus psychoacoustic features; anomaly detection with isolation forest or a random-miner. Industrial noise was a main problem; hammer or air pressure disturbances broke it most [V S14]. Faults were not catalogued; experts said many concern the four gear wheels, with pitting (impulsive) and circumferential noise types [V S14].
- **Worm-gear vibration.** For worm gears, worm breakout damage showed as changed amplitudes at gear-mesh harmonics; wheel wear showed as a difference in the 7.5 to 8.5 kHz band in a lab test; speed and torque affected the indicators [V S31]. Lab specifics (gear type, speed) differ from PPA's; transfer is **[I]**.
- **Commercial EOL systems** (comparison points only): Siemens Simcenter Anovis [V S13], BBS Automation e-drive EOL (NVH, back-EMF, cogging, ripple, resistance, insulation, resolver) [V S18], NI/Signal X NVH EOL EV tester [V S19], Marposs E.D.C. functional EOL for DC, AC, synchronous and asynchronous motors [V S17], Deutronic e-motor EOL [V S20]. All are built for EV-class drives, with price and scope far above a gate-motor jig. None publishes thresholds.
- **Current signature analysis (MCSA).** MCSA detects electrical and mechanical faults from the stator current spectrum, including bearing and gear faults [V S36, S36b]. For gears the signature is a modulation (sidebands) of the supply component. Small, slow gearboxes make the signal weak [I].
- **Hall and encoder checks.** "Hall/encoder order" is a standard EOL check [V S16]; for brushless drives, Hall misalignment can be found from harmonic analysis of signals with a Goertzel filter [V S34].

### 3.2 Standards and what they actually apply to

| Standard | What it covers | Numbers found | Applicability here |
|---|---|---|---|
| **EN 12453 / EN 12445** (gate safety, force measurement) | Safety in use of power-operated doors and gates; force test method | Four limits: dynamic force Fd 400 N (opening gap 50 to 500 mm) or 1400 N above that; dynamic time Td up to 0.75 s above 150 N; static residual force Fs up to 150 N; final force Fe up to 25 N after 5 s [V S21, S22]. Often cited: Fd peak ≤ 400 N up to 0.5 m, ≤ 1400 N beyond [V S22]. | **System level, installer test** on the installed gate. Not an EOL motor test. It does show that the central's slow-down ramp and current limiter decide the result, so the DUT's ramp behaviour matters [V S21]. The jig is not a force test. |
| **ISO 20816-1:2016** | General guidelines for evaluating machine vibration on rotating machines (replaced ISO 10816-1) | Zones A to D. Old ISO 10816-1 "class I, small machines up to 15 kW" boundaries in broadband RMS velocity 10 to 1000 Hz: A/B 0.71, B/C 1.8, C/D 4.5 mm/s [V S24, S25] | Written for machines in service, much larger and mounted differently. PPA motors are fractional kW and measured on a fixture. Use only as scale reference. Thresholds must come from golden units [I]. |
| **IEC 60034-14** | Vibration of rotating machines with shaft height ≥ 56 mm, DC and three-phase AC | Free suspension, 56 ≤ H ≤ 132 mm: grade A 2.8 mm/s RMS (45 um), grade B 1.1 mm/s RMS (18 um). Velocity measure for 600 to 15,000 rpm [V S27] | **Not applicable as written**: scope excludes single-phase machines, and PPA motors are likely below H = 56 mm [I, motor frame size U]. It is a useful order-of-magnitude comparison for a three-phase motor on soft suspension. |
| **ISO 21940-11 (formerly ISO 1940-1)** | Balance quality grades for rigid rotors | G = e_per x angular speed. G2.5 for standard electric motors, G6.3 general process machinery [V S26]. Example: G2.5 at 3000 rpm gives about 8 g·mm per kg [V S26]. At 3480 rpm (364 rad/s): e_per = 2.5 x 1000 / 364 = 6.9 g·mm/kg [I, arithmetic]. For an assumed 0.5 kg rotor that is 3.4 g·mm [I, rotor mass U]. | Gives the order of residual unbalance for the 3480 rpm Legero rotor; measuring it on the line needs a balancing machine, not the jig. |
| **IEC 60034-9 (noise)** | Noise limits for rotating machines | Not fetched. No number reported. | **[U]** Not researched; add only if the user needs acoustic limits. |

### 3.3 Sampling and frequency guidance (from the sources plus arithmetic)

- Acoustic or vibration bandwidth for gear faults: **about 0.8 to 5 kHz** (impulses) [V S14]; wheel wear in a lab worm gear in **7.5 to 8.5 kHz** [V S31]. So a usable accelerometer needs a flat band to at least 5 kHz, preferably 10 kHz, and ODR of at least 2.5 x the top band: **12.8 to 25.6 kHz**. The IIS3DWB class sensor in the previous study (about 26.7 kHz ODR) fits [per previous study].
- Record length: the research case used about 5.2 s per direction [V S14]. For frequency separation of 2 x line (120 Hz) from 2 x rotor speed (116 Hz, Legero), the bins must be finer than 4 Hz: a **1 s window gives 1 Hz resolution** [I, arithmetic].
- Siemens also recommends including a few full revolutions of the slowest shaft in geared motors [V S14: "a few full cycles of the slowest shaft"]. For the Legero at 1:30 the output shaft turns at about 1.93 Hz, so 10 s gives about 19 output revolutions [I].

---

## 4. Task 4: updated conclusions per motor type and per family

### 4.1 Expected signatures from the real motor data

All frequency values below use PPA's rated speeds and the 60 Hz mains used in Brazil's 127/220 V networks [V S9]. PPA centrals accept 50 or 60 Hz [V S1].

| Quantity | Single-phase, Legero (2-pole) | Single-phase, Mono/SP (4-pole) | Three-phase induction on inverter (Jetflex) | BLDC (Jetflex Brushless) |
|---|---|---|---|---|
| Rated rotor speed | 3480 rpm = **58.0 Hz** | 1740 rpm = **29.0 Hz** | up to 5800 rpm = 96.7 Hz at 200 Hz output [V S9]; runs also at 10 to 50 Hz ramp [V S1] | up to 4500 rpm = 75 Hz [V S9] |
| Slip | 3.3 % [I] (sync 3600) | 3.3 % [I] (sync 1800) | about 3.3 % at max [I]; varies with load | none (synchronous) |
| Electrical line | **2 x mains = 120 Hz** (100 Hz at 50 Hz) [V S28, S29, S30] | 120 Hz | 2 x inverter output (up to 400 Hz at 200 Hz), PWM carrier **[U]** (kHz range) | commutation orders from pole count **[U]** |
| Beat to watch | 2 x rotor speed = 116 Hz is 4 Hz below 120 Hz: a 2-pole case where "twice rotational speed" and "twice supply frequency" sit close together, which BK notes can combine a mechanical and a magnetic cause [V S28]. Resolve with at least 1 s windows [I]. | 2 x rotor = 58 Hz, well apart from 120 Hz | Components track the commanded frequency; need order tracking [I] | Cogging excitation at harmonics of LCM(poles, slots) per revolution [V S32]; needs pole/slot data **[U]** |
| Output shaft speed (1:30 or 1:23) | 116 rpm = 1.93 Hz | 1:23 gives 75.7 rpm = 1.26 Hz; 1:30 gives 58 rpm = 0.97 Hz | 1:30 at 5800 rpm gives 193 rpm = 3.2 Hz; at the 50 Hz ramp about 0.8 Hz | 1:30 at 4500 rpm gives 150 rpm = 2.5 Hz |
| Gear-mesh frequency | **Unknown**: needs per-stage tooth counts. Formula: GMF = teeth x shaft speed of that stage [V S35]. For a worm stage GMF = worm speed x number of worm starts (5 starts on tilt spindles [V S9] refers to the spindle nut, not a worm). | Same | Same | Same |
| Typical window in the repo jig | 10 s forward, 10 s reverse (Legero/Hibrida tables) | SP: 5 s coast rows | about 1 s rows (Triflex) | n/a |

Bearing defect frequencies cannot be calculated: bearing type and geometry are not public **[U]**. As a rule of thumb for small deep-groove bearings with 7 to 9 balls, outer-race and inner-race frequencies fall at roughly 3 to 5 x shaft frequency (about 170 to 290 Hz at 58 Hz) **[I, standard condition-monitoring rule of thumb, not from a fetched source]**.

### 4.2 Sensor choice and DUT-signal re-use, per motor type

**Single-phase AC (Legero, Hibrida, SP, probably Axis):**

- Fixed speed, so absolute-frequency bands work. Track the peak near 58 Hz or 29 Hz within a few percent (slip changes with supply voltage and load) and 2 x mains.
- **Accelerometer** on the motor end shield or gearbox flange, radial axis, plus axial if possible. Place it on the same rigid fixture point every time (mounting repeatability is the dominant false-reject risk, previous study section 6).
- **Mains current and power** at the fixture outlet: start-up current, start time, steady current, power factor. Capacitor errors change them directly [I]. This is the cheapest strong sensor for fault 1 and also catches 7, 8, 18, 20.
- **DUT encoder**: Legero, Hibrida and some SP carry the two-channel encoder in the gearbox [V S3, S4, S9]. SP analog variants have none [V S9]. For SP analog the only motion proof today is the operator.
- **Second shaft encoder:** the motor shaft is inside the gearbox. A coupling to it is unlikely [I]. If the gearbox cover offers access, a magnetic encoder on a shaft end (not on the output wheel) could work **[U]**.

**Three-phase induction on inverter (Full Range, Facility, Connect):**

- Rotor speed follows the commanded frequency; the DUT reports it on its PROG [V S2]. Order tracking against the encoder, not fixed bands.
- The **DUT encoder is a quadrature pair (A, B) in the gearbox** [V S1, S2]. Tapping A/B in the test cable (in parallel to the central) gives kHz speed and direction data. Electrical level and supply are **[U]** (must be measured; PPA's central supplies 15 V to accessories [V S1]).
- The DUT already limits current at 3 A RMS and 5 A RMS peak [V S1]. Whether it reports current on the jig UART is **[U]** (Q1).
- Mains-side current is a weaker feature here because the inverter decouples the motor from the line [I]. Phase-current sensing on the inverter output would need high-frequency isolation; judged **not worth it** for EOL [I].
- **Accelerometer** works but the speed varies in the short Triflex rows (about 1.27 s each), so use order tracking against the tapped encoder and keep the analysis to RMS, band energy per row, and impacts [I]. The Facility and Full Range jig rows are the shortest windows in the repo.
- Inverter-fed noise: switching edges couple into cables. Shielded cables and a digital-output accelerometer, as in the previous study.

**BLDC (Jetflex Brushless / Triflex IA / Connect 24 V):**

- Hall sensors and a position encoder exist (Connect Brushless manual snippet: motor, encoder, limit sensors [V S38]; Triflex Connect 24V uses encoder plus reeds [V S8]).
- Signatures: Hall order check, cogging or ripple at LCM(poles, slots) harmonics [V S32], torque ripple from Hall faults [V S33].
- Which jig family (if any) uses BLDC is **[U]**; do not baseline BLDC until the family mapping is known.

### 4.3 Where the previous study's verdicts change

| Item | Previous study | Revised | Why |
|---|---|---|---|
| Motor type per family (O1) | "Not stated" for all | Known for 6 of 8; Axis and Facility Axis open; BLDC mapping open | [V S7, S8, S1, S2, S3, S4] |
| Shaft access (O4) | Open; "induction frames usually accessible [I]" | **Unlikely**: gearbox-integrated motorredutor, encoder inside the gearbox | [V S1, S2] The earlier inference that three-phase frames have accessible shafts is **not supported** by PPA's design |
| DUT encoder type (O5) | Unknown (optical, Hall, magnetic) | Two-channel (A, B) "Reed Digital" patented encoder; SP analog variants have none | [V S1, S2, S4, S9] |
| Second external encoder as a core idea | "Strong fit" on SP; Full Range encoder-first | **Defer or drop** for most families; keep only for SP-without-encoder if a shaft end exists | No shaft access; DUT already has A/B |
| Accelerometer for Legero/Hibrida/Axis | "Strong fit (long steady state)" | **Confirmed and stronger**: fixed 58 Hz or 29 Hz speed, 120 Hz line, 10 s windows | [V S9] and repo tables |
| Triflex Full Range encoder-first | "Candidate, encoder-first; short windows limit spectral" | Encoder-first still right, but via **tapping the DUT's A/B**, not a second encoder | Cheaper, no mounting; level check needed |
| Current sensing | Not a main approach | **Added**: mains current and power for single-phase families | Capacitor and winding faults are the most likely electrical-with-mechanical faults (section 2) |
| Fault list | Missing (O2) | 20-item seed list | Section 2.2 |
| S3 upgrade | Not needed | Still not needed | Rates and band needs fit the ESP32 for feature-based processing |

### 4.4 Revised per-family verdict table

"Old" is the verdict in section 1.6 of the previous study.

| Family | Motor (conf.) | Best first sensor | Second shaft encoder | Old verdict | Revised verdict |
|---|---|---|---|---|---|
| Agility Legero | Single-phase 3480 rpm (H) | Accelerometer + mains current | Drop as first choice (shaft in gearbox) | Best candidate for pilot | **DO as the pilot** (accelerometer + current logging first) |
| Agility Hibrida | Single-phase 1740 rpm class (H/M) | Accelerometer + mains current | Drop as first choice | Good candidate | **DO** after Legero, as a separate baseline (speed and capacitor differ) |
| Agility Axis | Likely single-phase (L) | As Hibrida | Defer | Good candidate (V1.2 unconfirmed) | **DEFER** until PPA confirms motor type and model existence |
| Agility SP | Single-phase (H); some variants have no encoder (H) | Accelerometer + mains current; encoder tap only on encoder variants | Keep as the one place where a motion sensor is high value; needs a shaft end [U] | High value, first priority | **DO**, same rig as Legero; mains current also proves the motor ran. Bench-check which SP variants have encoders |
| Triflex Full Range | Three-phase induction on inverter (H) | Tap of DUT A/B encoder + accelerometer with order tracking | Drop | Candidate, encoder-first | **DEFER** (short 1.27 s rows; wait for UART or PROG data answer Q1) |
| Triflex Connect | Standard: inverter induction (M); brushless/24 V variants exist | As Full Range | Drop | Defer until J12 | **DEFER** (J12 and variant mapping first) |
| Triflex Facility | Three-phase induction (H) | As Full Range | Drop | Candidate after J13 | **DEFER** until J13; same rig as Full Range |
| Triflex Facility Axis | Unknown (L) | As Facility | Drop | Candidate after J13 | **DEFER** |
| Agility Cancela | Not applicable | n/a | n/a | Out of scope | **Out of scope** |

### 4.5 Revised recommendation (versus the previous study)

- **DO now (cheap, reversible, no Prog PCB or firmware change):**
  1. Ask PPA engineering and the central team the questions in section 5 (Q1 to Q10).
  2. Phase 1 data logging on **Legero, then SP, then Hibrida**: accelerometer (about 25 kHz class, mounted on a fixed fixture point) and a mains current/power meter in the test outlet, operator verdict recorded per unit. Seed the fault library from section 2.2 rows 1, 2, 4, 5, 9.
  3. On Triflex, capture the DUT A/B encoder lines with a lab logic analyser to size the kHz tap and learn the electrical level, before any Prog hardware decision.
- **DEFER:** on-Prog integration, S3, any Triflex hardware work until Q1 and J12/J13 are resolved, Axis until the model is confirmed.
- **DROP as the first choice:** an external encoder on the motor shaft. Reconsider only if PPA confirms accessible shaft ends on a family.
- **What would reverse this:** PPA confirms the jig UART exposes current or fault bits (then software-only work could beat a new sensor); or the operator miss rate is already low (previous study R14, O9); or shaft-end access is confirmed on SP.
- Safety: the DUT is mains-powered and the inverter centrals keep capacitor charge ("BUS" LED); do not touch the power region while lit [V S1]. Any current sensor at the fixture must be isolated.

---

## 5. Task 5: remaining unknowns and the exact questions

**Questions for PPA engineering or the central firmware team:**

| # | Question | Why it matters |
|---|---|---|
| Q1 | Do the jig UART response bytes the Prog ignores (Pop: bytes 3, 6 to 8, 10; Triflex: 3, 4, 7 to 14 incl. `AD_Tst_Cp`) carry motor current, applied frequency, or fault flags (overcurrent, encoder fail, Hall fail)? The PROG shows applied frequency and encoder in real time on the same central [V S2], so the data exists inside the DUT. | Could replace a hardware sensor with a software read |
| Q2 | What are the assembly-line fault categories, scrap and rework counts per family for the last 6 to 12 months, and which ones the operator currently catches or misses? | Replaces the proposal in 2.2 with a real fault list |
| Q3 | Which motor type does each jig model use: Agility Axis (V1.0 to V1.2), Triflex Facility Axis, Triflex Connect (standard, Brushless, 24 V)? | Axis and Facility Axis are unverified; Connect has BLDC variants |
| Q4 | For each motorredutor under test: motor frame size, pole count (BLDC), rotor mass, gear type per stage (worm, spur, helical), tooth counts, total ratio, bearings (type and position), and where the DUT encoder sits (motor shaft or an intermediate shaft) | Gear-mesh and bearing frequencies; sensor placement |
| Q5 | Encoder: pulses per motor revolution, electrical levels, supply, open-collector or push-pull, cable pinout on the test fixture, and whether the line fixture can add a parallel tap | A/B tap feasibility and PCNT sizing |
| Q6 | Which SP variants have no encoder (analog limit only)? Is the SP jig test meant to prove motion? | SP has no pass/fail path in the repo today (see `docs/jiga-familia-agility-sp.md`) |
| Q7 | Is the motor tested alone on a test bench (no gate, no load), clamped how, and at what supply voltage and frequency (127/220 V, 50 or 60 Hz)? | Fixture stiffness and supply define thresholds |
| Q8 | Line takt time and the test-time budget per unit (jig tables take 27 s to 152 s today) | Sets the measurement window |
| Q9 | Is a mains current or power sensor allowed at the test outlet, and who owns the electrical safety review? | Section 4.2 option |
| Q10 | Does the central expose the `'H'` status (overcurrent, overheat, encoder failure bits per `docs/connect-protocol.md`) during a jig session, or only after leaving it? | Previous study O11 |

**Unknowns public sources cannot answer:** gear type and tooth counts, bearing models, encoder resolution and levels, BLDC pole/slot data, PWM carrier frequency, the real line fault rates, the PPA internal EOL limits, and the Axis product mapping.

**Things I did not or could not fetch:** `manualslib.com` pages returned HTTP 403, so manual contents came from PPA's own PDFs and search snippets; several Reclame Aqui complaint pages returned 403 (snippets only); Scribd documents are paywalled (snippets only); ISO and IEC standards are paid, so numbers come from public previews or secondary summaries and should be checked against the standard before they enter any spec; IEC 60034-9 was not researched.

---

## 6. Method notes and limits

- PPA spec pages were scraped from the public product pages. Several pages conflict with their own names (examples: "Dz Cube Jetflex Brushless" showing single-phase 3480 rpm and capacitors; "BV Potenza Jetflex Brushless 24V" showing single-phase 1740 rpm; "Dz Portale Jetflex" showing "Brushless DC" while "Dz Portale Jetflex Brushless CO" shows single-phase). I only used rows whose type matches the technology page (Mono 1740 rpm, Legero 3480 rpm, Jetflex three-phase 5800 rpm max) as high confidence.
- Complaint sources are anecdotal and may be about installed units and distributors, not the factory process.
- Gear-mesh frequency, bearing tones and EOL thresholds are not computed because the inputs are not public. Formulas are given so the numbers can be filled after Q4.
- No claim here proves the accelerometer or current sensor beats the operator. That still needs the labelled seeded-fault study of the previous study's section 7.

---

## 7. Sources (accessed 2026-11-30)

PPA primary documents and pages:

- S1 Triflex Full Range manual P30906 Rev 10: https://media.ppa.com.br/files/P30906_Manual_Triflex_Full_Range_REV10_1770756146901.pdf
- S2 Triflex Facility manual P04902 Rev 5: https://media.ppa.com.br/files/P04902_Central_TriflexFacility_REV5_1762797271370.pdf
- S3 Agility Híbrida manual P32227 Rev 3: https://media.ppa.com.br/files/P32227-MANUAL-DE-INSTRUCOES-AGILITY-HIBRIDA-REV3_1790945851479.pdf
- S4 Agility Legero manual P31059 Rev 7: https://media.ppa.com.br/files/P31059_-_MANUAL_CENTRAL_AGILITY_LEGERO_-_REV7_SITE-1_1707929442647.pdf
- S5 PPA Agility manual (English, P09852): https://ismartgate.com/manuals/PPA_Agility_manual.pdf
- S6 Triflex Full Range Display manual P30531 Rev 7: https://media.ppa.com.br/files/P30531_Central_TriflexFullRangeDisplay_REV7_1710447988603.pdf
- S7 PPA technologies: https://www.ppa.com.br/brasil/technologies ; /mono ; /sp ; /legero ; /jetflex ; /jetflex-brushless ; /24v ; /dc-24v (same base path)
- S8 PPA control boards: https://www.ppa.com.br/brasil/products/centrais-de-comando/mono ; /sp ; /legero ; /jetflex ; product pages under `/mono/agility-hibrida`, `/sp/agility-sp`, `/legero/agility-legero`, `/jetflex/triflex-connect`, `/jetflex/triflex-facility`, `/jetflex/triflex-fullrange-1`, `/jetflex/triflex-ia-1`, `/jetflex/triflex-connect-24v`, `/mono/agility-pop-freio`
- S9 PPA operator spec pages (representative): https://ppa.com.br/brasil/products/automatizadores-basculantes/bv-potenza/bv-potenza-legero ; https://www.ppa.com.br/brasil/products/automatizadores-basculantes/bv-levante/bv-levante-jetflex ; and `.../automatizadores-basculantes/bv-levante/{bv-levante-legero,bv-levante-mono,bv-levante-sp-mono}`, `.../bv-penta/{bv-penta-condominium-legero,bv-penta-condominium-mono,bv-penta-condominium-sp-mono,bv-penta-jetflex,bv-penta-jetflex-brushless}`, `.../bv-portale/bv-portale-jetflex-brushless`, `.../bv-torsion/bv-torsion-lux-jetflex`, `.../automatizadores-deslizantes/{dz-stark/dz-stark-legero,dz-stark/dz-stark-sp,dz-stark/dz-stark-jetflex,dz-cube/dz-cube-jetflex,dz-ind/dz-ind-jetflex-brushless,dz-hub/dz-hub-r-jetflex-ia}`, `.../automatizadores-pivotantes/pivo-sk/{pivo-sk-jetflex,pivo-sk-mono}` (all under https://www.ppa.com.br/brasil/products/)
- S10 Levante Axis announcement: https://www.ppa.com.br/brasil/news/geral/ppa-lanca-levante-axis-novo-automatizador-para-portoes-basculantes-focado-em-velocidade-versatilidade-e-eficiencia-de-instalacao ; https://ppa.com.br/brasil/products/automatizadores-basculantes/levante-axis/levante-axis-mono

Field and technician sources:

- S11a Complaint, sliding operator, bearing/seal/friction set/iron wheel: https://www.reclameaqui.com.br/ppa-portas-e-portoes-automaticas/assistencia-tecnica_-jpcOLrZ8E6MTz09/ (fetched in full)
- S11b Complaint, SK pivot operators (bearing, stator; snippet only): https://www.reclameaqui.com.br/ppa-portas-e-portoes-automaticas/motores-pivotante-sk-com-varios-defeitos_a6QrPbhm3stMmdPd/
- S11c Complaint, DZ Stark 600 slow closing (snippet only): https://www.reclameaqui.com.br/ppa-portas-e-portoes-automaticas/titulo-motor-ppa-dz-stark-apresentou-defeito-com-apenas-um-mes-de-uso-e-preciso-de-solucao-pela-garantia__pjJAqGlClFcgal2/
- S11d Complaint, DZ Stark Legero recurring (snippet only): https://www.reclameaqui.com.br/ppa-portas-e-portoes-automaticas/motor-de-portao-com-defeito-recorrente-apos-1-ano-e-meio-de-uso_xsyjzY2C2QECwGmb/
- S11e https://www.reclameaqui.com.br/ppa-portas-e-portoes-automaticas/problemas-recorrentes-com-motores-ppa-dz-stark-leggero-hibrida-para-portao-de-correr_XvJZIX7gBUQNEENt/
- S12 ARPE (relay maker) diagnostic order: https://www.arpe.com.br/rele-capacitor-ou-placa-central-de-portao/
- S37 Spare parts lists: https://www.tecgates.com.br/motor-deslizante/pecas-motor-dz-ppa ; https://www.mercadolivre.com.br/shorts/clips/pK5NbF/eixo-dz-home-custom-coroa-z22-engr-z14-ppa-analogica-a16986
- S38 Triflex Connect Brushless manual (Scribd, snippet only): https://pt.scribd.com/document/445051412/MANUAL-TRIFLEX-CONNECT-BRUSHLESS-Rev-0-pdf ; https://es.scribd.com/document/452525459/Placa-motor-PPA-pdf
- S39 Triflex CE manual, encoder test: https://www.manualslib.com/manual/3391506/Ppa-Triflex-Ce-Ppa-002.html?page=7 (snippet only)
- S40 Repair blog snippets: https://supersegms.com.br/blog/motor-de-portao-fazendo-barulho-esquentando-campo-grande-ms/ ; https://www.cpacomputadores.com.br/sugestomotor-portao-fraco-parando-no-meio

EOL and literature:

- S13 Siemens, Noise and Vibration Based End of Line Testing: https://community.sw.siemens.com/articles/en_US/Knowledge/Noise-and-Vibration-Based-End-of-Line-Testing
- S14 Acoustic anomaly detection, EOL of geared motors (arXiv 2211.01716): https://arxiv.org/abs/2211.01716 ; PDF https://arxiv.org/pdf/2211.01716
- S15 BMW/Fraunhofer, statistical characteristics of drives on EOL benches: https://pub.dega-akustik.de/DAGA_2021/data/articles/000103.pdf
- S16 SOLO, EOL motor test bench: https://www.solomotorcontrollers.com/blog/end-of-line-motor-testing/
- S17 Marposs: https://www.marposs.com/eng/application/end-of-line-testing-of-electric-motors
- S18 BBS Automation: https://www.bbsautomation.com/en/expertise/testing-technologies/eol-testing
- S19 NI Signal X NVH EOL: https://www.ni.com/content/dam/web/pdfs/Signal_X_NVH_EOL_EV_Motor_Tester.pdf
- S20 Deutronic: https://www.deutronic.com/produkte/end-of-line-eol-motor-test-system/
- S28 B&K, vibration diagnostics for industrial electric motor drives (BO0269): https://www.bksv.com/media/doc/BO0269.pdf
- S29 Magnetostriction, 100/120 Hz: https://www.cbmconnect.com/magnetostriction-2/
- S30 Vib Matters, stator problems, 2 x line frequency: https://www.advancesiamtech.com/filesdirectserver/itp1/z_itp_06082023h8qx/VibMatters-March2017z-z1131224208841.pdf
- S31 Vibration analysis of worm gears (PHM Society): http://www.papers.phmsociety.org/index.php/phme/article/download/5061/2912
- S32 BLDC cogging excitation (IEEE Trans. Magnetics): http://ieeexplore.ieee.org/document/5928991/
- S33 Hall sensor fault effects in BLDC: http://www.komag.org/journal/download.html?file_name=6260bf252162fa8f6b1c0bae6539a4641.pdf
- S34 Hall misalignment by harmonic analysis: http://repository-empedu-rd.ekt.gr/empedu-rd/bitstream/123456789/1308/1/SD-007587.pdf
- S35 Gear mesh frequency: https://www.fabrico.io/blog/gear-mesh-frequency/
- S36 MCSA for gear and bearing faults: https://ieeexplore.ieee.org/document/8397840/ ; S36b https://surveillance7.sciencesconf.org/conference/surveillance7/33_gear_fault_diagnosis_by_motor_current_analysis_application_to.pdf

Standards:

- S21 EN 12453 force limits (summary): https://portail-systeme.fr/blogs/guide-portail/mise-en-conformite-portail-motorise
- S22 Force meter instructions quoting EN 12445 limits: https://www.microtronics.it/files/Istruzioni_blueforce_basic_eng.pdf (snippet)
- S23 UK HSE bulletin on revision of powered door standards: https://www.hse.gov.uk/safetybulletins/revision-standards-powered-doors.htm (not read beyond snippet)
- S24 Old ISO 10816-1 class table: https://vibromera.eu/fr/calculators/vibration-severity-chart/
- S25 ISO 20816-1 record: https://www.iso.org/standard/89921.html (and https://www.iso.org/standard/63180.html)
- S26 ISO 21940-11 balance grades: https://www.fabrico.io/blog/iso-21940-balance-quality-grades/
- S27 IEC 60034-14:2018 preview: https://cdn.standards.iteh.ai/samples/100311/bf839e25774743c9a10b20c63a910f11/IEC-60034-14-2018.pdf
