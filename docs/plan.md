# autoMD — project plan

**autoMD** is a small device that listens while you jam, names
the chords as they happen, and keeps a history of the progressions you
played. You and the musicians you play with can then see and share what
happened.

Supersedes an earlier stage-pedal plan (deleted 2026-12-20). Porting the KFX
effects to a second chip read as the same project twice. This one is a
different DSP problem (analysis, not effects) and a different system shape
(device + app + sharing), and it closes the same embedded-audio gaps from
[skills-fit-by-domain.md](../../job_apps/audiowatch/analysis/2026-12-20/skills-fit-by-domain.md).

**The name replaces the old autoMD.** The existing repo
(`C:\Users\karst\Documents\auto_md_archive`) is an AI-generated desktop prototype of
the idea: MIDI in, chord naming, harmonic reduction, progression grouping.
This plan **is** autoMD now. The prototype is only a reference and test
viewer, and nothing from it is a resume claim. The device firmware, the DSP
and the sharing layer must be your own work.

**Deadline: 2027-01-03** (a two-week sprint, about 45 h). §6 is the sprint;
§5 is the longer roadmap.

---

## 1. The goal, in musician terms

1. **While jamming:** glance down and see the chord being played right now,
   big enough to read on stage.
2. **After jamming:** scroll a timeline of the session: chords, how long
   each lasted, the progressions that repeated, the key, the tempo.
3. **Learning on the fly:** when someone else plays something, see what it
   was and how it works ("that's I–V–vi–IV in G"), and play along.
4. **Sharing:** send a jam to a friend as a link or a chart. They need no
   install, no account, and no copy of your hardware.

Every design choice below is judged against those four.

## 2. Skills it must develop

The same Core gaps as before (S1–S10 in the pedal doc), re-mapped to this
project. "How" is where it shows up in autoMD. The last column is the
interview rank and the questions it lets you answer from your own work
([interview_prep/questions.md](../../job_apps/interview_prep/questions.md)).

| # | Skill | How autoMD proves it | Interview rank · questions |
|---|---|---|---|
| S1 | MCU bring-up | Board bring-up, clocks, flash/PSRAM layout, boot time to "listening" | 2 C · C6, C7 |
| S2 | **RTOS** | FreeRTOS task split: capture → analysis → transport → storage, with queues and priorities | 7 RTOS · O2, O3, O5, O9 · P22 |
| S3 | **I2S + DMA** | Microphone and/or line ADC over I2S with DMA ring buffers; capture verified on a logic analyzer | 10 buses · S5, S6 · P23 |
| S4 | Hardware debug | JTAG over USB, logic-analyzer captures of I2S and BLE timing, a debug diary | 1 projects · P26; 15 STAR (a debugging story) |
| S5 | Optimisation | FFT + chroma per block within a cycle budget; measured CPU headroom and latency | 7 RTOS · O7; 9 DSP · D7 |
| S6 | Algorithm → embedded C | Python reference detector first; the C port matches it on a recorded test set, in CI | 2 C · C9; 9 DSP · D4 · P24 |
| S7 | **Spectral DSP** | FFT, chroma/pitch-class profiles, onset detection, temporal smoothing — the gap the pedal left open | 9 DSP · D1, D7 |
| S8 | Measurement | Chord accuracy on a labelled set; strum-to-display latency | 9 DSP · D9 · P25 |
| S9 | Reliability | Never interrupts the instrument signal; survives disconnects and power loss without losing the session | 7 RTOS · O10 · P23 |
| S10 | **USB/BLE MIDI** | Standard BLE-MIDI and USB-MIDI output: any app can read it, not just yours | 10 buses · S1 (protocol trade-offs) |

P21 ("walk me through autoMD") draws on all ten, and it can't be answered
until Jan 3.

New on top of those, and valued by the same employers: **BLE** (Bose,
Shure, Sennheiser, Sonova), and a **product-level spec** (latency, accuracy,
battery life).

---

## 3. Brainstorm

### 3.1 How it hears

| Option | Good for | Cost |
|---|---|---|
| **I2S MEMS mic** (room listening) | Any instrument and acoustic guitars; no cables; sits on the table at a jam — the most *shareable* form | Room noise, multiple instruments at once; lower accuracy |
| **Instrument input with a buffered thru** (1/4" in, 1/4" out) | Electric guitar or bass; clean signal; high accuracy | Needs a small analog buffer; one instrument only |
| Clip-on piezo (headstock, like a clip tuner) | Acoustic guitar without the room noise | Piezo needs a hi-Z buffer; odd frequency response |
| Line in from a mixer aux | Hears the whole band at FOH | Same multi-instrument problem as the mic |

**Decided (owner, 2026-12-20): instrument input with a buffered thru,
from the sprint.** The device sits in the signal chain like a tuner:
guitar → autoMD → anything (amp, pedalboard, KFX on the FPGA, an audio
interface). It **taps** the signal and passes it on untouched. The mic is
dropped from the sprint and stays a later option for acoustic sessions.

#### 3.1a Analog front end

```
            9 V pedal supply ─► reverse diode ─► 100 µF ─► Vref = 4.5 V (10k/10k + 47 µF)

 IN jack ─► 100 nF ─┬─► TL072 A (unity buffer) ─┬─► 10 µF ─► 100 Ω ─► THRU/OUT jack
                     │   input 1 MΩ to Vref      │           100 kΩ to gnd (pop)
                     │                           │
                     └ 1 MΩ to Vref              └─► TL072 B (gain ×2–4, trim pot)
                                                       ─► 1 µF ─► PCM1808 L in ─I2S─► ESP32-S3
                                                                 (MCLK from ESP32)
```

- **The thru never touches the firmware.** The ESP32 can crash, reboot or
  be unplugged, and the guitar still reaches the amp. Only the loss of the
  9 V supply cuts it.
  - Phase 2 closes that last case with a **relay bypass**. It hard-wires
    IN → OUT when de-energised, which is how commercial buffers fail safe.
- **More than one output:** use a **TL074** (quad) instead of the TL072.
  Then two buffered outs (amp + another processor) and the ADC stage each
  get their own op-amp, so a short on one jack can't load the others.
- **Level:** a guitar peaks at roughly 0.1–1 V. The PCM1808's full scale is
  about 3 Vpp at 5 V, so stage B needs a gain of 2–4. Set it with the trim
  pot against your hottest pickup.
- **Relation to KFX:** KFX's only op-amp is an **LM358P unity-gain buffer on
  the expression-pedal wiper**, a DC control signal (KFX `WIRING.md`). Its
  guitar went straight into the DE1-SoC LINE IN with no buffer. autoMD's
  JFET buffer on the *audio* path is therefore new work, not a repeat. The
  LM358 is the wrong part here: it has crossover distortion and a slew rate
  too low for a clean thru.
- **Part count** (one IN, one THRU):

  | Part | Qty | Notes |
  |---|---|---|
  | TL081 | 2 | Buffer/thru, ADC gain. A 3rd for a second OUT |
  | PCM1808 module | 1 | +1 spare |
  | 1/4" jack | 2 | +1 for a second OUT |
  | 1N4007 | 1 | Supply reverse protection |
  | 10 kΩ trim pot | 1 | ADC-stage gain |
  | 1 MΩ | 2 | Input bias + input pulldown |
  | 10 kΩ | 3 | Vref divider ×2, gain-stage feedback |
  | 100 kΩ, 100 Ω | 1 each | Per output: pop pulldown, series |
  | 100 nF | 4 | Input coupling, one decoupling per op-amp, spare |
  | 1 µF | 1 | Into the PCM1808 |
  | 10 µF | 1 | Per output, coupling |
  | 47 µF, 100 µF | 1 each | Vref filter, supply bulk |
  | 8-pin DIP socket | 2 | On hand |
- **Grounds:** the 9 V supply and the ESP32's USB share one ground at a
  single point. If a laptop is on the USB and an amp on the thru, expect
  some hum. Log it as a finding, not a failure.

### 3.2 How it names chords

- **MVP:** FFT → chroma (12 pitch-class energies) → match against templates
  for triads and sevenths → smooth over time so the name doesn't flicker
  between strums.
- **Onset detection** (spectral flux) marks each strum. That gives tempo and
  a natural point to commit the next chord.
- **Bass-note detection** for inversions and slash chords (C/E).
- **Key estimation** from the running chroma, then roman numerals relative
  to the key. That is what makes it a *learning* tool rather than a label
  printer.
- **Temporal model (HMM/Viterbi)** over beats: chords tend to change on
  beats and follow likely transitions. This removes most single-frame errors.
- **Harmonic reduction:** report the underlying chord, not every passing
  note. Re-derive the prototype's idea yourself; don't copy it.
- **Later — tiny ML:** a small classifier trained on your own labelled
  recordings, run on the device. Covers the ML rows in the Bose and Qualcomm
  postings.

### 3.3 Where the work runs

| Architecture | Device does | Phone/web does | Verdict |
|---|---|---|---|
| A — device streams audio | Capture only | All DSP | Easiest DSP, but little embedded content and heavy BLE bandwidth. ✗ |
| **B — device detects, app remembers** | Capture, DSP, chord + onset events | History, progressions, key/roman numerals, sharing | **Chosen.** The embedded part is real; the app stays simple; tiny BLE traffic |
| C — all on device | Everything, including history and a display | Nothing | Great standalone, but sharing still needs an app. A later add-on to B (§3.6) |

### 3.4 Protocol

- **Standard first:** chord tones as note-ons, onset pulses as a CC, and the
  chord name in SysEx, over **BLE-MIDI** and **USB-MIDI**. Then GarageBand,
  any DAW, the old desktop prototype and a web page can all read it with no
  custom driver. The prototype's README already sketches this shape (`F0 7D <label> F7`, CC20).
  Re-specify it yourself as a short protocol document with a version byte.
- Timestamps on every event (BLE-MIDI carries them), so the history is
  accurate even when BLE delivery jitters.

### 3.5 History and learning

- **Session timeline:** every chord with start time, duration, confidence.
- **Progression finder:** repeated 2/4/8-bar patterns, named in roman
  numerals ("vi–IV–I–V — the 'Axis' progression").
- **"What key are we in?"** live, with the scale shown for soloing.
- **Chord diagrams** for the detected chord (open shape + barre shape), so a
  beginner can join in.
- **Practice loop:** pick a progression from the history, and it scores your
  changes for timing against the tempo it heard.
- **Song-ish recall:** "you played this same progression on Dec 22" (match
  across sessions).

### 3.6 Sharing

- **A web app, not a native app.** A static page on GitHub Pages reads the
  device over **Web Bluetooth / Web MIDI**. A friend opens a link — no
  install. Chrome on Android and desktop supports this; **iOS Safari does
  not**, so iPhone users get the exports below or a BLE-MIDI-capable app.
- **Exports:** chord chart (ChordPro/text), MIDI file, a PNG "jam card" of
  the progression, and a share link that encodes the session in the URL (no
  server).
- **Multi-device jam (later):** each player has a autoMD. ESP-NOW or BLE
  merges them into one timeline per instrument, and shows when bass and
  guitar disagree.
- **On-device OLED (later):** the current chord, huge, readable on stage
  without a phone.

### 3.7 Stage trust — kept from the pedal idea, and stronger here

- **The analysis can crash; the signal can't.** With the instrument input,
  the thru path is a plain analog buffer. autoMD only *taps* the signal, so
  a firmware fault can never cut the guitar. That is the cleanest version of
  the "fails safe" promise.
- **Never lose a session:** history is written to flash in small journaled
  records, so pulling power loses at most the last few seconds.
- **Reconnects on its own** when the phone drops BLE, and buffers events
  meanwhile.
- **Measured spec in the README:** chord accuracy, strum-to-display
  latency, battery hours, boot time.

### 3.8 Bigger swings (not for the sprint)

- A KiCad PCB + 3D-printed enclosure: something you can hand a friend.
- Battery + charging, low-power listening (wake on sound).
- Multi-instrument separation from the mic (bass register vs the rest).
- Open-source the hardware and protocol so other musicians can build one.

---

## 4. Hardware choice

| Option | For | Against |
|---|---|---|
| **ESP32-S3 dev board** | BLE + Wi-Fi + native USB on one cheap chip; FreeRTOS is built into ESP-IDF (closes S2 by default); vector instructions and a DSP library (esp-dsp FFT); PSRAM variants hold long histories; huge community, so **other musicians can build one** | Xtensa core, not Arm Cortex-M. ESP-IDF hides the startup code and the I2S/DMA plumbing unless you go to its low-level layer, so S1/S3 are thinner than on an STM32 |
| STM32F746G-DISCO (previous plan) | Arm Cortex-M7, on-board codec and debugger; deepest bare-metal story | No BLE or Wi-Fi; expensive and big; nobody else will buy one to use your project |
| nRF5340 DK (Cortex-M33 + BLE, Zephyr) | Arm *and* BLE; Zephyr is named by ADAM Audio | Needs an external ADC; Zephyr's learning curve is a real risk in two weeks |
| Daisy Seed | Audio codec, Cortex-M7 | No wireless; would need a second chip for sharing |

**Pick: ESP32-S3.** The goal is a thing other musicians use, and only the
ESP32-S3 makes that cheap and wireless in two weeks. Recover the depth it
hides by:
- **writing the I2S ring-buffer pipeline yourself** (not the audio
  framework), and
- **reading the low-level I2S/GDMA registers** for the capture path, and
  documenting what the driver does.

Two side benefits:
- The S3 is an **Xtensa** core, the same family as Tensilica HiFi audio DSPs
  and the Intel ISS question in the skills doc.
- **Arm stays covered elsewhere:** KFX's DE1-SoC has a Cortex-A9, and the
  skills doc's Project C uses it.

---

## 5. Roadmap after the sprint (order, not dates)

1. Instrument input with buffered thru (analog buffer on perfboard).
2. Key + roman numerals, progression finder, practice loop in the web app.
3. HMM smoothing and bass/inversions; then a tiny ML classifier.
4. On-device OLED; journaled history on flash.
5. Battery, PCB, enclosure; publish the build so friends can make one.
6. Multi-device jam merge.

**Parked (owner, 2026-12-20): a combo Inst/Line input with a gain pot.** The
sketch was:
- a DPDT Inst/Line switch with a −12 dB line pad;
- a panel gain pot on the ADC path only, with the thru kept at unity;
- an optional balanced receiver.

About a weekend of work.

---

## 6. Sprint plan — to 2027-01-03 (~47 h)

**Changed 2026-12-21:**
- **Parts arrive earlier than planned.** The ESP32-S3 boards and the
  PCM1808s come Dec 22, and the 1/4" jacks Dec 23.
- **Dec 27 is now a day off.**

So bring-up moves *forward* to Dec 26: it was only waiting on the board.
The rest of the original order stands, the web page keeps its day, and the
sprint is still about 47 h.

"Builds" is the §2 skill each day proves. "Interview answer" is the one you
can write that evening; the probes are in
[interview_prep/project-defence.md](../../job_apps/interview_prep/project-defence.md#automd-lands-jan-3).

| Date | h | Work | Done when | Builds | Interview answer |
|---|---|---|---|---|---|
| **Sat Dec 20** | 3 | **Order the §7 kit.** Install ESP-IDF. Record 30+ labelled strummed chords (guitar → audio interface → WAV) | Order placed; test set on disk | S8 | — |
| Sun Dec 21 | 5 | Python reference: FFT → chroma → templates → smoothing, plus spectral-flux onsets. An accuracy script for the test set | Accuracy number on your own recordings | S7, S8 | How did you validate the algorithm before hardware? (D7) |
| Mon Dec 22 | 5 | C port of the detector, built on the host; match the reference within tolerance. **Board smoke test when it arrives (30 m):** flash hello-world on both USB ports, check that the native port enumerates | C matches Python on all 30 clips; both boards flash | S6, S1 | P24 |
| Tue Dec 23 | 5 | **Build the analog front end** (§3.1a) on the breadboard and check it with the audio interface alone: guitar → buffer → interface. **Until the jacks arrive, clip onto the tip and sleeve of a 1/4" cable's plug with alligator clips**: tip is signal, sleeve is ground. The thru should sound identical to a cable. Set the ADC-stage gain only once real jacks are in, since clip leads pick up hum. Unity tests + CI if time | Thru is clean; ADC-stage level set | S9 | Why the thru can't fail (D1) |
| Dec 24–25 | 0 | Off | — | — | — |
| Fri Dec 26 | 5 | Bring-up; ESP32 drives MCLK and the PCM1808 delivers I2S, captured with DMA into your own ring buffer; dump raw audio over USB to a WAV on the PC. Logic-analyzer capture of BCLK/LRCK/DATA | A clean guitar recording made *by the device* | S1, S3, S4 | Draw the I2S frame from your capture (S5, S6, P23) |
| Sat Dec 27 | 0 | Off | — | — | — |
| Sun Dec 28 | 5 | FreeRTOS split (capture / analysis / transport); detector running on the device; cycle counts per block | Chords print over serial in real time | S2, S5 | P22 (O2, O3, O5) |
| Mon Dec 29 | 5 | BLE-MIDI service (NimBLE) sending the protocol; check with a phone BLE-MIDI app | A phone app sees chord events | S10 | Why standard BLE-MIDI |
| Tue Dec 30 | 5 | Web page (Web Bluetooth MIDI): live chord, session history list, text-chart export; host it on GitHub Pages | A friend's laptop or Android phone shows your chords from a link | S10 | — |
| Dec 31–Jan 1 | 0 | Off | — | — | — |
| Fri Jan 2 | 5 | Measure strum-to-display latency and on-device accuracy; logic-analyzer capture of I2S; fix the worst bug (debug diary) | Measured spec table | S4, S8 | P25; the debug-diary story (STAR) |
| **Sat Jan 3** | 4 | README with spec table + demo video of a jam; pin claims in `docs/projects/automd.md`; resume line | Pinned, shareable link works | all | P21; the autoMD defence sheet |

**Cut, in order, if behind:**
1. The web page — use the old desktop prototype over USB-MIDI as the viewer.
2. BLE — fall back to USB-MIDI.
3. The text-chart export.

**Never cut:** the reference detector and test set, device capture plus
on-device detection, and the measured latency and accuracy.

**The Jan 3 claim** (once pinned):

> ESP32-S3 real-time chord and onset detector: I2S/DMA audio capture,
> FreeRTOS pipeline, FFT/chroma DSP validated against a Python reference on
> a labelled set (accuracy X%, latency Y ms). Streams standard BLE-MIDI to a
> zero-install web app that logs and shares jam sessions.

---

## 7. Hardware

**The parts list now lives in [parts.md](parts.md):**
- the order list with links,
- what's already on hand,
- the front-end bill of materials,
- the phase 2 and 3 parts.

Sprint order, CAD$69.94:
- Freenove ESP32-S3 2-pack, 16 MB
- PCM1808 ×2
- 1/4" jacks

The logic analyzer is optional: the DE1-SoC with SignalTap does the same
job. The breadboard, jumpers and 9 V snap are on hand.

The rest of this section is kept as the reasoning behind those choices.

### 7.1 Sprint kit — reasoning

| Item | Qty | Est. | Why |
|---|---|---|---|
| **ESP32-S3 dev board with native USB and PSRAM** (e.g. Espressif ESP32-S3-DevKitC-1, N8R8 variant) | 2 | $20–30 each | One to develop on; one to hand a friend for testing, or as a spare |
| **PCM1808 I2S ADC module** | 2 | ~$11–16 each | Instrument input to the ESP32. Buy a spare: these modules are cheap and their solder joints are inconsistent |
| ~~TL072~~ — **on hand: TL081CP ×3** (UBC 2023 kit) | 0 | $0 | Single JFET op-amps, the same die as half a TL072. One for the buffer/thru, one for the ADC gain stage, and the third for a second output |
| **1/4" mono panel jacks** (4-pack) | 1 | ~$15 | IN + THRU, with two spares for a second out |
| 9 V battery snap, or a 2.1 mm DC barrel jack for a pedal supply | 1 | ~$5–8 | 9 V for the TL081s. A battery has no ground loop with the laptop, which makes it the quieter choice for the sprint. Reverse protection: **1N4007, on hand** |
| 9 V center-negative pedal supply — only if you don't own one | 0–1 | $15–20 | Powers the analog side |
| 10 kΩ trim pot | 1 | from stock | ADC-stage gain |
| USB logic analyzer, 8-ch 24 MHz (sigrok/PulseView) | 1 | $15–25 | I2S captures, timing (S3, S4) |
| Breadboard + jumper kit (830 + 400 points, F/F, F/M, M/M) | 1 | $20 | Separate from the CPEN412 kit, which stays with the course |
| USB-C cables (data-capable) — only if none on hand | 0–2 | $0–10 | Power, flashing, USB-MIDI. Many cables are charge-only; check that one enumerates |
| **Sprint total** | | **~$118–129** | With the Freenove 2-pack ($32.95) in place of the generic S3 boards; see [parts.md](parts.md) |

The jacks have solder lugs. Tin short leads onto them so they can plug into
the breadboard (soldering iron needed, see §7.2).

**Chosen board: Freenove FNK0099B 2-pack** (Amazon.ca B0DHJZ1V81), $32.95,
ships from Amazon, arrives Dec 22.
- 8 MB flash + 8 MB PSRAM (N8R8).
- Two USB-C ports: native USB-OTG, and a CH34x serial uploader.
- Two USB-A→C cables included, so there's no cable to buy.

Debug consequence: JTAG is available **only on the native port**. A review
notes that the CH34x port can't do OpenOCD. So debug over native USB JTAG
until USB-MIDI takes that port. After that the console moves to the CH34x
port, and BLE-MIDI is the main transport anyway.

**Board requirements**, if buying something else:
- **It must be an S3.** That gives native USB for USB-MIDI, BLE, and the
  vector instructions esp-dsp uses. The plain ESP32 has no native USB, the
  S2 has no BLE, and the C3 is single-core RISC-V.
- **Two USB ports** ("USB" + "UART"). With one native port in use as
  USB-MIDI, the console stays on the other. A single-port board (Seeed XIAO
  ESP32S3) works, but you lose the console whenever USB-MIDI is up.
- **Flash ≥ 4 MB**, 8 MB comfortable.
- **PSRAM is optional.** The detector fits in the S3's 512 KB SRAM, and in
  architecture B the history lives in the app. N8R2, N8R8 and N16R8 are all
  fine; plain N8 works for the sprint.

**On hand:**
- **UBC 2023 kit:**
  - TL081CP ×3
  - LM358P ×2 (fine for a non-audio-path stage only)
  - 1N4007 ×10
  - 1N4148
  - 2N3904/2N3906
  - 7805
  - 8-pin sockets
- **Elegoo breadboard power module:** 5 V / 3.3 V rails, barrel or USB in.
  Its rails are regulated, so it **cannot** supply the TL081s' 9 V.
- Trim pot, header pins.

Resistors and capacitors are assumed on hand. The **Arduino Pro Micro**
(ATmega32U4, 16 MHz, 8-bit, 2.5 KB RAM, no I2S) can't run FFT/chroma at
audio rates. It stays out of the build.

### 7.2 Phase 2 — fail-safe thru, off the breadboard

| Item | Qty | Est. | Why |
|---|---|---|---|
| DPDT signal relay, 5 V coil (Omron G5V-2 or Panasonic TQ2) | 1–2 | ~$3 each at DigiKey (Amazon sells 10-packs at ~$47) | Hard-wired IN → OUT bypass when power is lost (§3.1a) |
| Perfboard or stripboard | 1 | $10 | Moves the front end off the breadboard |
| OPA2134 (lower-noise upgrade of the TL072) | 1 | $5–8 | Optional |
| Soldering iron + solder (if you don't own one) | 1 | $45–60 | Jacks (needed in the sprint) and the perfboard |
| INMP441 I2S mic (3-pack) | 1 | ~$17 | Acoustic sessions without a pickup |

### 7.3 Phase 3 — standalone and shareable

| Item | Est. | Why |
|---|---|---|
| 0.96–1.3" I2C OLED (SSD1306/SH1106) | $8–15 | Current chord on the device |
| LiPo cell + charger/protection board | $15–25 | Portable for jams |
| Enclosure (3D print or a project box) | $10–20 | Something you can hand over |
| Custom PCB, 5 boards (KiCad → a PCB fab) | $30–60 incl. shipping | The shareable build |

### 7.4 Already have or free

**CPEN412 2026 WT2 kit** (on hand, but **reserved for the course**, so
nothing in the sprint depends on it). These are optional later uses, if a
part is free after the course or you buy a duplicate:

| Part | Use in autoMD |
|---|---|
| Female/male + male/male jumpers (Adafruit 826, 759), half breadboard (DFRobot FIT0096) | Not used; §7.1 buys a separate set |
| USB-TTL serial cable (Adafruit 954) | Backup console on UART0 while native USB is busy as USB-MIDI. It also lets you debug when the USB stack crashes |
| **W25Q32 SPI flash, 32 Mbit** | **Session journal on your own SPI flash driver** (§3.7). The S3 has on-board flash, but writing the driver yourself (JEDEC ID, page program, sector erase, wear-aware journaling) is bare-metal depth that ESP-IDF otherwise hides. A phase 2 item, or the Jan 2 slot if ahead |
| 24LC1026 I2C EEPROM, 1 Mbit | Settings and calibration (tuning reference, mic gain, BLE name). Optional |
| 4.7 kΩ resistors ×2 | I2C pull-ups for the EEPROM and the phase 3 OLED |
| PCF8591 ADC/DAC module | **Not for audio.** It is 8-bit and I2C-limited to a few kHz. Use it for a knob or pot (sensitivity, display brightness) |
| MCP2551 CAN transceivers ×2 | No use here |

- **Audio interface** (for recording the labelled test set) — assumed owned
  as a producer.
- **Software:** ESP-IDF (FreeRTOS, NimBLE, esp-dsp), Python/NumPy/librosa
  for the reference, Unity, GitHub Actions + Pages, PulseView.
