# autoMD — parts

The parts list for [plan.md](plan.md). The
circuit is §3.1a of that doc, and the sprint plan is §6.

Prices are Amazon.ca in CAD, seen on 2026-12-20, before tax. They change, so
check each page for the price and that it says **"Ships from Amazon"** (Prime).
**Ordered.** The boards and PCM1808s arrive Dec 22, and the jacks Dec 23.
Until the jacks come, alligator clips on a cable's plug stand in for them
(plan §6, Dec 23). Bring-up is Dec 26.

---

## 1. Order now (sprint)

| # | Item | Qty | Link | ~CAD | Notes |
|---|---|---|---|---|---|
| 1 | **Freenove ESP32-S3 board, 16 MB Flash 2 Pack** (FNK0099K) | 1 pack | [B0FRRJCDHF](https://www.amazon.ca/dp/B0FRRJCDHF) | $35.95 | N16R8 (16 MB flash, 8 MB PSRAM), native USB-OTG + CH34x port, 2 USB cables included. Arrives Dec 22. The 8 MB pack ([B0DHJZ1V81](https://www.amazon.ca/dp/B0DHJZ1V81), $32.95) is identical apart from flash size |
| 2 | **PCM1808 I2S ADC module, 2-pack** (Smartmiao SZ) | 1 pack | [B0FHRRF56L](https://www.amazon.ca/dp/B0FHRRF56L) | $18.00 | 1 + 1 spare. Ships from Amazon, Dec 22. **No reviews, 1 left.** In the photos, check for a pin header with SCK (MCLK), BCK, LRC, OUT, FMT, MD0 and MD1. Fallbacks: [generic](https://www.amazon.ca/PCM1808-Single-Ended-Analog-Input-Decoder-Amplifier/dp/B0C5QTDR7L), [GODIYMODULES](https://www.amazon.ca/PCM1808-Single-Ended-Analog-Input-Decoder-Amplifier/dp/B0D9LNGBD1). Skip the Rakstore board, which generates its own clocks |
| 3 | **1/4" mono panel jacks, 10-pack** (VGEBY1) | 1 | [B07Z9F1Y7B](https://www.amazon.ca/dp/B07Z9F1Y7B) | $15.99 | IN + THRU + a 2nd OUT, plus spares. Ships from Amazon, Dec 23. Open-frame TS with solder lugs |
| 4 | USB logic analyzer, 8 ch / 24 MHz — **optional**, see below | 0–1 | [HiLetgo](https://www.amazon.ca/HiLetgo-Analyzer-Device-Channel-Arduino/dp/B077LSG5P2) | ~$23 | For I2S captures in PulseView |
| | **Total** | | | **$69.94**, or ~$93 with the analyzer | The breadboard, jumpers and 9 V battery snap are on hand |

**Why a logic analyzer, and the free alternative.**
- **What goes wrong:** the most common failure at bring-up (Dec 26) is a PCM1808 that
  returns all zeros or noise, because of no MCLK, the wrong MCLK/BCLK ratio,
  the wrong data format, or a swapped pin.
- **What firmware alone sees:** "the buffer is zeros" — the same symptom for
  all of those causes.
- **What a capture shows:** which clock is missing or which edge the data
  changes on, within minutes.
- **What else it does:** it measures timing. Toggle a GPIO when a chord is
  detected and read the delay against the audio frames.
- **Why it matters for the resume:** it is the evidence behind "I2S
  verified on a logic analyzer" and the debug diary (skills S3/S4 in §2).

**Free alternative: the DE1-SoC with SignalTap.** Its GPIO header is 3.3 V,
the same as the ESP32. Wire BCLK/LRCK/DATA/MCLK into it and capture with
SignalTap, which you already know from KFX. That costs only setup time.
So skip the analyzer unless you want a quicker way to plug in a capture.

### Only if you don't have one

| Item | ~CAD | Why |
|---|---|---|
| Soldering iron + solder | $45–60 | The jacks have solder lugs; tin short leads onto them for the breadboard. PCM1808 header pins too |
| 9 V center-negative pedal supply + 2.1 mm DC barrel jack | $20–30 | Instead of the battery, once the thru works |

---

## 2. Already on hand

| Part | Qty | From | Use |
|---|---|---|---|
| **TL081CP** JFET op-amp | 3 | UBC 2023 kit | Buffer/thru, ADC gain stage, 2nd OUT |
| FQU13N10L N-channel logic-level MOSFET (IPAK) | 1 | owned | Optional reverse protection with no voltage drop. It goes in the ground return: drain → battery −, source → circuit ground, gate → +9 V through 10 kΩ. Its body diode conducts first, so it switches on only when the battery is the right way round |
| MC7805ACT 5 V regulator | 1 | owned | Optional: powers the PCM1808's analog 5 V from the 9 V battery instead of noisy USB 5 V. Needs 0.33 µF in and 0.1 µF out. Dropout is about 2 V, so it works until the battery falls to about 7 V |
| No diode on hand | — | — | Not needed: the keyed 9 V snap makes a backwards connection unlikely, and the FQU13N10L above does the job if wanted |
| Breadboard + jumpers | — | owned (not the CPEN412 set) | Front end and ESP32 wiring |
| 9 V battery snap | 1 | owned | Powers the op-amps. A battery has no ground loop with the laptop, which makes it the quietest option for the sprint |
| 8-pin DIP socket | 2 | UBC 2023 kit | For the TL081s |
| Trim pot | 1 | parts bag | ADC-stage gain |
| Header pins | strip | parts bag | PCM1808 module |
| Resistors, capacitors | stock | assumed | See §3 |
| Audio interface | 1 | owned | Testing the front end before the ESP32 arrives; recording the test set |

**On hand but not used:**
- **LM358P:** distorts audio and slews too slowly for the thru. This was KFX's
  expression-pedal buffer, a DC control signal.
- **7805, NE555, 74HC00/04/173, 2N3904/2N3906, 1N4148:** not needed.
- **Elegoo breadboard power module:** its regulated 5 V / 3.3 V rails can't
  supply the TL081s' 9 V. The PCM1808 takes 5 V / 3.3 V from the ESP32
  instead.
- **Arduino Pro Micro:** 8-bit, 2.5 KB RAM, no I2S. Too small for FFT at
  audio rates.
- **CPEN412 kit:** reserved for the course. Optional later uses:
  - W25Q32 SPI flash for the session journal, with your own driver
  - 24LC1026 EEPROM for settings
  - 4.7 kΩ resistors as I2C pull-ups
  - PCF8591 for reading a knob only, not audio

---

## 3. Bill of materials — analog front end

**For the pedal, use the 5 V circuit in [wiring.md](../esp32/docs/wiring.md) instead (2026-12-26).**
It has one LM358P in place of the TL081s, and needs no 9 V. The list below is the earlier 9 V design.

One IN, one THRU. Add the "2nd OUT" column for a second buffered output.

| Part | Qty | +2nd OUT | Where it goes |
|---|---|---|---|
| TL081CP | 2 | +1 | A: unity buffer → THRU. B: gain ×2–4 → PCM1808 |
| PCM1808 module | 1 | — | Left input; I2S to the ESP32 |
| 1/4" jack | 2 | +1 | IN, THRU |
| Reverse protection: skip, or the FQU13N10L MOSFET (on hand) | 0–1 | — | Optional with a keyed battery snap |
| 10 kΩ trim pot | 1 | — | Stage B gain |
| 1 MΩ | 2 | — | Input bias to Vref; input pulldown |
| 10 kΩ | 3 | — | Vref divider ×2; stage B feedback |
| 100 kΩ | 1 | +1 | Output pop pulldown |
| 100 Ω | 1 | +1 | Output series |
| 100 nF | 4 | +1 | Input coupling; one decoupling per op-amp; spare |
| 1 µF | 1 | — | Coupling into the PCM1808 |
| 10 µF | 1 | +1 | Output coupling |
| 47 µF | 1 | — | Vref filter |
| 100 µF | 1 | — | Supply bulk |
| 8-pin DIP socket | 2 | +1 | Op-amps |

**Wiring to the ESP32-S3**, four I2S lines and power:
- **Signals:** MCLK, BCLK, LRCK (WS) and DOUT go to free GPIOs. Choose the
  pins in firmware, avoiding the strapping and PSRAM pins.
- **Power:** 5 V and 3.3 V for the PCM1808 come from the board.
- **Ground:** one common ground with the 9 V side, joined at a single point.

---

## 4. Later

### Phase 2 — fail-safe thru, off the breadboard

| Item | Qty | ~CAD | Where | Why |
|---|---|---|---|---|
| DPDT signal relay, 5 V coil (Omron G5V-2 or Panasonic TQ2) | 1–2 | ~$3 each | DigiKey (Amazon only has 10-packs at ~$47) | Hard-wires IN → OUT when power is lost |
| Perfboard or stripboard | 1 | $10 | any | Moves the front end off the breadboard |
| OPA2134 | 1 | $5–8 | DigiKey | Optional lower-noise op-amp || INMP441 I2S mic, 3-pack | 1 | ~$17 | [HiLetgo](https://www.amazon.ca/HiLetgo-Omnidirectional-Microphone-Precision-Sensitivity/dp/B0CDWX48DW) | Acoustic sessions without a pickup |

### Phase 3 — standalone and shareable

| Item | ~CAD | Why |
|---|---|---|
| 0.96–1.3" I2C OLED (SSD1306/SH1106) | $8–15 | Current chord on the device |
| LiPo cell + charger/protection board | $15–25 | Portable for jams |
| Enclosure (3D print or project box) | $10–20 | Something to hand a friend |
| Custom PCB ×5 (KiCad → a PCB fab) | $30–60 | The shareable build |
