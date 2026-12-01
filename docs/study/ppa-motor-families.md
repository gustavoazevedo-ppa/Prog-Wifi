# PPA motor and automation families: reference

Standalone factual reference. No recommendations. Compiled 2026-11-30 from public PPA pages and manuals.
Manufacturer: Motoppar da Amazônia Indústria e Comércio de Eletrônicos Ltda (brand PPA), Manaus-AM; PPA products are sold from Garça-SP (Grupo Motoppar) [P1, P2].

Labels: **[V]** stated by the cited source. **[I]** inferred from stated values (reasoning given). **[U]** not stated publicly / unverified.
Confidence: H = PPA primary page or manual; M = PPA page with the pairing inferred; L = inferred or the source conflicts with itself.
Source IDs are resolved to URLs in the list at the end. Several PPA spec pages contradict their own product names (section 5); those rows are marked L.

## 1. Technologies (how PPA classes motors)

| Technology | Motor, in PPA wording | Source |
|---|---|---|
| Mono | Single-phase AC induction motor, best cost, moderate flow | [T-mono] |
| SP | Single-phase AC induction, optimised reduction set, faster than Mono | [T-sp] |
| Legero | Single-phase AC induction, "high rotation", fastest single-phase | [T-legero] |
| Jetflex | Three-phase AC induction motor with frequency inverter | [T-jetflex] |
| Jetflex Brushless | Three-phase brushless DC motor, "AI" adapts to equipment condition | [T-bl] |
| 24V | Brushless DC 24 V, battery capable | [T-24v] |
| DC 24V | DC 24 V motors (Linea Duo telescopic, Linea Slim) | [T-dc24] |

## 2. Control boards (centrals)

| Central | Technology / motor | Supply | Travel sensing | Features (as stated) | Encoder / sensors | Source | Conf. |
|---|---|---|---|---|---|---|---|
| Agility Legero | Legero, single-phase AC | 90-240 V auto; 12 V 450 mA source | Digital (encoder) / hybrid (encoder + reed) | Jumper setup by gate type, 82 rolling-code TX, lock and light outputs, PROG, Connect/PPA ON | EA / EB encoder LEDs; FCF / FCA reed LEDs; motor capacitor terminal | [C-legero], [M-legero] | H |
| Agility SP | SP, single-phase AC | 90-240 V auto | Page says digital / hybrid; page text duplicates the Legero list and links the Legero manual P31059 | as Legero | as Legero [I]; some SP operators list only an analog limit (section 3) | [C-sp] | M |
| Agility Híbrida | Mono, single-phase AC ("for single-phase induction motor") | 100-240 V, 50-60 Hz (manual); bivolt auto | Analog (reed + magnet + timer), hybrid (encoder + reed), or digital (encoder) | Electronic clutch (force), electronic brake (8 levels), ramp and ramp torque (8 levels), jumpers: motor model, fast/slow, heavy/light, DZ/BV; PROG; Wi-Fi Connect; 12 V 450 mA | EA/EB encoder, FCF/FCA reeds; motor start capacitor connector | [C-hib], [M-hib] | H |
| Agility Pop Freio | Mono, single-phase | bivolt auto | Analog | Brake adjustment | n/a | [C-pop] | H |
| Agility Euro, Levare, Top GT, Plus, Dupla 5T | Mono | n/a | n/a | not collected | n/a | [C-mono] | L (listing only) |
| Triflex Full Range | Jetflex, three-phase induction via inverter | 127/220 V auto, 50 or 60 Hz; 15 V accessory supply (300-400 mA) | Encoder, or encoder + reed ("hybrid"); reed alone not allowed | Output frequency gates 60-200 Hz, barriers 20-80 Hz; ramp speed 10-50 Hz (gates), 4-20 Hz (barriers); start speed 20-100 Hz; force 20-100 %; ABS deceleration; anti-crush by current sensing; no-break standby; master/slave; 256 TX; 433.92 MHz | Two sensors A/B inside the reduction box, LEDs ENCA/ENCB; patented "Reed Digital"; default start zone 4 encoder pulses | [M-fr], [C-fr] | H |
| Triflex Facility | Jetflex, three-phase induction via inverter | bivolt 127/220 V | Digital or hybrid | Auto-learning from one command; PROG in 3 languages; up to 100 TX; PROG shows encoder travel and the Hz applied to the motor in real time | Two sensors in the reduction box (encoder, "Reed Digital") | [M-fac], [C-fac] | H |
| Triflex Connect | Jetflex, "inverter for AC motors" | bivolt 127/220 V | Digital or hybrid | Stand-by for no-break; DIP switch, PROG, PROG-APP programming | Encoder (Reed Digital, per Connect manual snippet) | [C-conn], [M-conn] | M |
| Triflex Connect Brushless | brushless | n/a | n/a | n/a | Manual snippet: motor, encoder, limit sensors | [M-connbl] | L (snippet only) |
| Triflex Connect 24V | 24 V motor, 130 W | 85-265 VAC, 50/60 Hz; 24 V battery | Encoder + magnetic reeds (hybrid) | PROG, Wi-Fi Connect | Encoder + reeds | [C-conn24] | H |
| Triflex IA | Inverter for brushless motors, "AI" | bivolt auto | Hybrid or digital | Graphic display, independent open/close photocell inputs | [U] | [C-ia] | H (type) |
| Triflex Connect Ind, Triflex V2 | Jetflex family | n/a | n/a | not collected | n/a | [C-jet] | L (listing only) |
| Axis (central) | No "Agility Axis" or "Facility Axis" central found on PPA's site | | | | | [U] | L |

Fault indications on the inverter centrals (Full Range, Facility, Full Range Display): LED "SN" (Facility: "OSC" in the troubleshooting table) ~1 Hz = microcontroller alive; fast flash 0.1 s = power stage tripped for overcurrent or short circuit, central works again after 10 s; 2 flashes = EEPROM missing; 3 flashes = EEPROM invalid data; LED "BUS" = capacitor charge present, do not touch the power area; LEDs RDA/RDF = reed open/closed; CMD = input command; ENCA/ENCB = encoder channels. Troubleshooting entries: "SN flashing fast and motor stops: current sensor acting, may happen when the motor has problems; check stator resistance and motor current (below 3 A RMS average and 5 A RMS peak, max 2 s)"; "gate does not match stored travel: erase stored travel"; "gate stays open and closes on open command: memorisation done wrongly" [M-fr, M-fac, M-ia]. No numeric fault-code table was found [U].

## 3. Operators (motor and gearbox), representative models

Columns: type, rated rpm, reduction as printed ("1:30" is PPA's notation, meaning total reduction; gearbox type not stated [U]), gate weight limit, cycles per hour, open time (PPA measures at 1.4 m for tilt gates unless noted), travel sensing, capacitor. Power is given only as a fraction of HP in some retailer titles (1/4 HP, 1/3 HP, 1/2 HP) and is not on PPA's spec table [U for most].
All rows: source = PPA page `https://www.ppa.com.br/brasil/products/<category>/<family>/<product>` named in the Product column [P-spec]. Supply on all: 127/220 V.

**Tilt gates (automatizadores-basculantes)**

| Product | Motor [V] | Rated rpm | Reduction | Gate | Cycles/h | Open time | Travel sensing | Capacitor (127 / 220 V) | Other | Conf. |
|---|---|---|---|---|---|---|---|---|---|---|
| bv-potenza/bv-potenza-legero | Single-phase, 60 Hz | 3480 | 1:30 | 350 kg | 50 | 8.5 s | Digital or hybrid | 35 / 15 uF | Spindle 5/8", pitch 60 mm, 5 starts; nylon wheel with metal core; aluminium/steel rail; stroke 1.4-3 m | H |
| bv-levante/bv-levante-legero | Single-phase | 3480 | 1:30 | 300 kg | 30 | 8 s | Digital or hybrid | 35 / 15 uF | Spindle 1/2", pitch 62 mm; nylon wheel with metal core | H |
| bv-penta/bv-penta-condominium-legero | Single-phase | 3480 | 1:30 | 400 kg | 70 | 8.5 s | Digital or hybrid | 40 / 15 uF | Spindle 5/8" | H |
| bv-levante/bv-levante-mono | Single-phase | 1740 | 1:26 | 200 kg | 20 | 16.5 s | Analog | 25 / 12 uF | Nylon wheel | H |
| bv-levante/bv-levante-sp-mono | Single-phase | 1740 | 2:30 | 250 kg | 30 | 9.5 s | Hybrid | 25 / 12 uF | | H |
| bv-penta/bv-penta-condominium-mono | Single-phase | 1740 | 1:30 | 400 kg | 70 | 19 s | Analog or digital | 25 / 12 uF | | H |
| bv-penta/bv-penta-condominium-sp-mono | Single-phase | 1740 | 2:30 | 300 kg | 50 | 10 s | Analog | 25 / 12 uF | | H |
| bv-penta/bv-penta-condominium-jetflex | Single-phase (as printed; name says Jetflex) | 1740 | 2:30 | 350 kg | 70 | 10 s | Hybrid | 35 / 12 uF | Name/spec conflict | L |
| bv-levante/bv-levante-jetflex | Three-phase, max 200 Hz | 5800 max | 2:30 | 350 kg | 40 | 3 s | Hybrid | none | Spindle 1/2" pitch 62 mm, nylon wheel | H |
| bv-penta/bv-penta-jetflex | Three-phase, max 200 Hz | 5800 max | 2:30 | 450 kg | 80 | 3 s | Hybrid | none | Spindle 5/8" | H |
| bv-penta/bv-penta-jetflex-brushless | "Trifásico" (brushless) | 4500 max | 2:30 | 450 kg | 110 "intense" | 4 s | Hybrid | none | | M |
| bv-prime/bv-prime-smart-jetflex | Three-phase, max 200 Hz | 5800 max | 1:31 | 350 kg | 40 | 6.5 s | Hybrid | none | | H |
| bv-portale/bv-portale-jetflex | Three-phase, max 200 Hz | 5800 max | 1:30 | 400 kg | 50 | 3 s (at 1.35 m) | Hybrid | none | ISO 410 chain drive, steel Z11 outer gear, nylon-metal inner wheel | H |
| bv-portale/bv-portale-jetflex-brushless | Brushless DC | 4500 max | 1:30 | 500 kg | 60 "intense" | 4 s | Hybrid | none | ISO 410 chain, Z11 | H |
| bv-portale/bv-portale-mono | Single-phase, 3/4 | 1740 | 1:30 | 400 kg | 60 | 10 s | Analog | 25 / 12 uF | | H |
| bv-torsion/bv-torsion-lux-jetflex | Three-phase, max 200 Hz | 5800 max | **1:800** | 450 kg | 70 | 4 s | Hybrid | none | Bronze wheel | H |
| bv-torsion/bv-torsion-lux-mono | Single-phase, 220 V only | 1740 | 1:800 | 400 kg | 60 | 12 s | Analog | 12 uF | Bronze wheel | H |
| bv-potenza/bv-potenza-jetflex-brushless-24v | Page says single-phase 1740 rpm | 1740 | 2:30 | 250 kg | 30 | 10 s | Analog | 25 / 12 uF | Name/spec conflict | L |
| levante-axis/levante-axis-mono, levante-axis-jetflex | not on page [U] | [U] | [U] | [U] | [U] | "from 2 s" (news) | Digital (stated) | [U] | Left or right mounting, dual-motor use | M (news) |

**Sliding gates (automatizadores-deslizantes)**: weight limit and cycles/h are not in the extracted table [U]; retailer titles give DZ Stark Legero 350-500 kg, 20 cycles/h, 8.5 s, pinion Z14 or Z18 [R-ml].

| Product | Motor | Rated rpm | Reduction | Travel sensing | Capacitor | Conf. |
|---|---|---|---|---|---|---|
| dz-stark/dz-stark-legero; dz-stark-home/dz-stark-home-legero | Single-phase | 3480 | 1:30 | Analog, digital or hybrid | n/s | H |
| dz-stark/dz-stark-sp | Single-phase | 3480 | 1:30 | **Analog** | n/s | M |
| dz-stark/dz-stark-mono; dz-stark-home/dz-stark-home-mono | Single-phase | 1740 | 1:23 | Analog, digital or hybrid | n/s | H |
| dz-stark/dz-stark-jetflex; dz-stark-home/dz-stark-home-jetflex | Three-phase | 5800 | 1:30 | Digital or hybrid | none | H |
| dz-rio/dz-rio-legero | Single-phase | 3480 | 1:30 | Digital or hybrid | 35 / 15 uF | H |
| dz-rio/dz-rio-mono | Single-phase | 1740 | 1:23 | Analog or digital | 25 / 12 uF | H |
| dz-rio/dz-rio-jetflex; dz-cube/dz-cube-jetflex | Three-phase | 5800 | 1:23 | Hybrid | none | H |
| dz-eurus/dz-eurus-steel-legero | Single-phase | 3480 | 1:30 | n/s | 40 / 15 uF | H |
| dz-eurus/dz-eurus-mono, dz-fort/dz-fort-mono, dz-ind/dz-ind-mono | Single-phase | 1740 | 1:40 | Hybrid | 12 uF | H |
| dz-eurus/dz-eurus-steel-jetflex, dz-eurus-ind-jetflex | Three-phase | 5800 | 1:30 | Hybrid / digital | none | H |
| dz-condominium/dz-condominium-jetflex-1, dz-ind/dz-ind-jetflex, dz-predial/dz-predial-jetflex, dz-vantaggio/dz-vantaggio-ind-jetflex | Three-phase | 5800 max | 1:40 | Hybrid | none | H |
| dz-brutalle/dz-brutalle-jetflex | Three-phase | 5800 | 1:50 | Hybrid | none | H |
| dz-ind/dz-ind-jetflex-brushless | Brushless DC | 4500 max | 1:40 | Hybrid | none | H |
| dz-hub/dz-hub-r-jetflex-ia | "Trifásico Brushless" | 4500 | 1:30 | Digital or hybrid | none | M |
| dz-portale/dz-portale-jetflex | Page says Brushless DC | 4500 | 1:30 | Hybrid | none | L (conflicts with sibling pages) |
| dz-portale/dz-portale-mono, dz-vantaggio/dz-vantaggio-mono | Single-phase | 1740 | 1:30 / 1:23 | Analog (Vantaggio) or analog/digital (Portale) | 25 / 12 uF | H |
| dz-cube/dz-cube-jetflex-brushless, -ia | Page says single-phase 3480 rpm with Legero capacitors | 3480 | 1:30 | Digital or hybrid | 35 / 15 uF | L |
| dz-cube/dz-cube-mono | Single-phase | 1740 | 1:23 | Analog or digital | 25 / 12 uF | H |

**Swing gates (automatizadores-pivotantes)**

| Product | Motor | Rated rpm | Reduction | Leaf | Travel sensing | Capacitor | Conf. |
|---|---|---|---|---|---|---|---|
| pivo-sk/pivo-sk-jetflex (3 s per 90 deg standard, 5 s super; 30 cycles/h; spindle 1/2" pitch 30 mm; nylon wheel) | Three-phase, max 200 Hz | 5800 max | 1:31 | 175 kg | Hybrid | none | H |
| pivo-sk/pivo-sk-mono | Single-phase | 1740 | 1:31 | 125 kg | Analog | 20 / 8 uF | H |
| pivo-home/pivo-home-jetflex | Three-phase | 5800 | 1:23 | 175 kg | Hybrid | none | H |
| pivo-home/pivo-home-mono | Single-phase | 1740 | 1:23 | 125 kg | Analog | 25 / 12 uF | H |
| pivo-piston/pivo-piston-condominium-jetflex-brushless | Brushless DC | 4500 | 1:30 | 350 kg | Hybrid | none | H |
| pivo-piston/pivo-piston-condominium-mono | Single-phase | 1740 | 1:23 | 300 kg | Analog | 35 / 12 uF | H |
| pivo-aviao/pivo-aviao-jetflex | Three-phase | 5800 | 2:30 | 175 kg | Digital | none | H |

Barriers (cancelas-automaticas: Barrier Jetflex Brushless 200/600, BC1, K10, KD2): spec tables empty on the pages [U]. Doors (SPIN, RAC, rolling doors): listed as options in the Full Range manual, specs not collected [M-fr; U].

## 4. Per-family notes (jig family names used in this repo)

Mapping of repo names to PPA names is by name match; model-version suffixes (V2.3 etc.) are not documented publicly [U].

- **Agility Legero**: Legero central [C-legero]. Single-phase AC, 3480 rpm class (2-pole at 60 Hz [I: sync 3600 rpm, slip 3.3 %]), 1:30 reduction, capacitor 35-40 uF (127 V) / 15 uF (220 V) [P-spec]. Digital or hybrid limit, so an encoder exists on those variants [V]. Gearbox type and stage ratios: [U]. Encoder resolution: [U].
- **Agility Híbrida**: Mono central [C-hib]. Single-phase AC, 1740 rpm class (4-pole [I]), reductions 1:23 to 1:40 depending on product [P-spec]. Analog, hybrid or digital limit selectable [V]. Brake and clutch are electronic functions of the central [V].
- **Agility SP**: SP central [C-sp]. Single-phase AC. Some SP operators list analog (reed) limit only [P-spec], others hybrid. Encoder presence therefore varies by operator [I].
- **Agility Axis**: no central by this name found. "Axis" appears as a technology/line name for "Levante Axis" tilt-gate operators (open from 2 s, digital limit, Mono and Jetflex variants) [P-axis]. Motor type [U].
- **Triflex Full Range**: three-phase induction, inverter central, encoder A/B inside the gearbox plus optional reeds, current limit 3 A RMS average / 5 A peak [M-fr]. Operator rated up to 5800 rpm at 200 Hz [P-spec].
- **Triflex Connect**: inverter central for AC induction motors [C-conn]; variants for brushless and 24 V exist [C-conn24, M-connbl].
- **Triflex Facility / Facility Axis**: Facility is an inverter central for induction motors [C-fac]. "Facility Axis": not found [U].
- **Agility Cancela**: stub in the repo; PPA barrier operators exist [P-bar]; motor data [U].

Encoder facts across families: two sensors (A, B) in the reduction box for the Triflex centrals [M-fr, M-fac]; EA/EB LEDs on Agility centrals [M-legero, M-hib]; "Reed Digital" patent claim [M-fr]; reed and magnet hybrid limit [M-hib]. Resolution (pulses per motor or output revolution), electrical levels, and shaft position (motor shaft or intermediate shaft): not published [U]. Hall sensors in brushless products: stated only by manual snippets [M-connbl]; type and count [U].

## 5. Data quality notes

- PPA pages with name/spec conflicts (treated L): Dz Cube Jetflex Brushless and -IA (single-phase 3480 with capacitors); BV Potenza Jetflex Brushless 24V (single-phase 1740); BV Penta Jetflex Special Line (single-phase); Dz Portale Jetflex vs Dz Portale Jetflex Brushless CO; BV Penta Condominium Jetflex (single-phase).
- Rated rpm values fit standard pole counts (3480 = 2-pole, 1740 = 4-pole at 60 Hz; Jetflex 5800 rpm at 200 Hz = 4-pole [I]). Pole count of brushless motors: [U].
- Page "cycles per hour" and open times are PPA marketing figures measured under PPA's stated conditions.

## 6. Known failure modes (reported, not a PPA fault list)

PPA publishes no mechanical fault list or numeric fault-code table [U]. Reported items:

| Item | Where reported | Source | Conf. |
|---|---|---|---|
| Motor overcurrent or short: fast SN flash, power stage trips, re-arms after 10 s; "check stator resistance" | PPA manuals | [M-fr], [M-fac] | H |
| Wrong stored travel: gate brakes early or hits the stop | PPA manuals | [M-fr] | H |
| Encoder fault check: ENCA/ENCB LEDs must blink when the operator moves | PPA manuals | [M-fr], [M-ce] | H |
| Bearing and oil seal; then friction set, reducer pulley, iron wheel; shaft, bearings, oil; oil leak and noise (high-flow sliding operator, 2021 complaint) | Consumer complaint | [R-ra1] | L (one case) |
| Locked bearing, burnt stator (swing operators) | Complaint snippet | [R-ra2] | L |
| Slow closing after one month (DZ Stark 600); recurring defects (DZ Stark Legero) | Complaint snippets | [R-ra3], [R-ra4] | L |
| Weak capacitor: hum, slow start, stop mid-travel; worn gear or rack; poor lubrication; heavy gate | Technician blogs | [R-arpe], [R-blog] | L |
| Relay contacts wear or weld on reversing single-phase boards | Component-maker blog (commercial interest) | [R-arpe] | L |
| Spare parts sold for sliding operators: friction disc, wheels, shafts, bearings, armature, stator, fan and fan cover | Retailer lists | [R-parts] | M |

## Sources (accessed 2026-11-30)

- P1 https://media.ppa.com.br/files/P30906_Manual_Triflex_Full_Range_REV10_1770756146901.pdf (manufacturer block)
- P2 https://www.ppa.com.br/brasil (footer address)
- T-mono https://www.ppa.com.br/brasil/technologies/mono ; T-sp .../technologies/sp ; T-legero .../technologies/legero ; T-jetflex .../technologies/jetflex ; T-bl .../technologies/jetflex-brushless ; T-24v .../technologies/24v ; T-dc24 .../technologies/dc-24v (base https://www.ppa.com.br/brasil)
- C-mono https://www.ppa.com.br/brasil/products/centrais-de-comando/mono ; C-jet .../centrais-de-comando/jetflex ; C-legero .../centrais-de-comando/legero/agility-legero ; C-sp .../centrais-de-comando/sp/agility-sp ; C-hib .../centrais-de-comando/mono/agility-hibrida ; C-pop .../centrais-de-comando/mono/agility-pop-freio ; C-fr .../centrais-de-comando/jetflex/triflex-fullrange-1 ; C-fac .../centrais-de-comando/jetflex/triflex-facility ; C-conn .../centrais-de-comando/jetflex/triflex-connect ; C-conn24 .../centrais-de-comando/jetflex/triflex-connect-24v ; C-ia .../centrais-de-comando/jetflex/triflex-ia-1
- M-legero https://media.ppa.com.br/files/P31059_-_MANUAL_CENTRAL_AGILITY_LEGERO_-_REV7_SITE-1_1707929442647.pdf
- M-hib https://media.ppa.com.br/files/P32227-MANUAL-DE-INSTRUCOES-AGILITY-HIBRIDA-REV3_1790945851479.pdf
- M-fr https://media.ppa.com.br/files/P30906_Manual_Triflex_Full_Range_REV10_1770756146901.pdf
- M-fac https://media.ppa.com.br/files/P04902_Central_TriflexFacility_REV5_1762797271370.pdf
- M-ia https://media.ppa.com.br/files/P30531_Central_TriflexFullRangeDisplay_REV7_1710447988603.pdf
- M-conn https://pt.slideshare.net/slideshow/ppa-manual-triflex-connect-p04722-rev2/266773876 (snippet) ; M-connbl https://pt.scribd.com/document/445051412/MANUAL-TRIFLEX-CONNECT-BRUSHLESS-Rev-0-pdf (snippet) ; M-ce https://www.manualslib.com/manual/3391506/Ppa-Triflex-Ce-Ppa-002.html?page=7 (snippet)
- P-spec PPA spec pages under https://www.ppa.com.br/brasil/products/ (and https://ppa.com.br/brasil/products/): e.g. automatizadores-basculantes/bv-potenza/bv-potenza-legero, bv-levante/{bv-levante-legero,bv-levante-mono,bv-levante-sp-mono,bv-levante-jetflex}, bv-penta/{bv-penta-condominium-legero,-mono,-sp-mono,-jetflex,bv-penta-jetflex,bv-penta-jetflex-brushless}, bv-prime/bv-prime-smart-jetflex, bv-portale/{bv-portale-jetflex,-jetflex-brushless,-mono}, bv-torsion/{bv-torsion-lux-jetflex,-mono}; automatizadores-deslizantes/{dz-stark,dz-stark-home,dz-rio,dz-cube,dz-eurus,dz-fort,dz-ind,dz-condominium,dz-predial,dz-vantaggio,dz-brutalle,dz-hub,dz-portale}/...; automatizadores-pivotantes/{pivo-sk,pivo-home,pivo-piston,pivo-aviao}/...
- P-axis https://www.ppa.com.br/brasil/news/geral/ppa-lanca-levante-axis-novo-automatizador-para-portoes-basculantes-focado-em-velocidade-versatilidade-e-eficiencia-de-instalacao ; https://ppa.com.br/brasil/products/automatizadores-basculantes/levante-axis/levante-axis-mono
- P-bar https://www.ppa.com.br/brasil/products/cancelas-automaticas
- R-ml https://www.mercadolivre.com.br/kit-motor-deslizante-ppa-dz-stark-500-kg-legero-85-segundos-frequncia-60hz-tamanho-da-engrenagem-z14-220v/p/MLB28709410
- R-ra1 https://www.reclameaqui.com.br/ppa-portas-e-portoes-automaticas/assistencia-tecnica_-jpcOLrZ8E6MTz09/ ; R-ra2 .../motores-pivotante-sk-com-varios-defeitos_a6QrPbhm3stMmdPd/ ; R-ra3 .../titulo-motor-ppa-dz-stark-apresentou-defeito-com-apenas-um-mes-de-uso-e-preciso-de-solucao-pela-garantia__pjJAqGlClFcgal2/ ; R-ra4 .../motor-de-portao-com-defeito-recorrente-apos-1-ano-e-meio-de-uso_xsyjzY2C2QECwGmb/ (base https://www.reclameaqui.com.br/ppa-portas-e-portoes-automaticas)
- R-arpe https://www.arpe.com.br/rele-capacitor-ou-placa-central-de-portao/ ; R-blog https://supersegms.com.br/blog/motor-de-portao-fazendo-barulho-esquentando-campo-grande-ms/
- R-parts https://www.tecgates.com.br/motor-deslizante/pecas-motor-dz-ppa
