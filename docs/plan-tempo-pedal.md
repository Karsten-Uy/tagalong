# autoMD — pivot plan: a pedal for time-based effects that follows the band

**Status: exploring (2026-12-21).** This does not replace [plan.md](plan.md)
yet; the chord-naming plan stays as it is until you commit. The reasoning is
in [hci-walkthrough.md](hci-walkthrough.md) §5–7.

**Tags:**
- **[owner]** — your decision;
- **[Claude]** — a proposal or a fact, not decided;
- **TODO [owner]** — under CLAUDE.md you write it, Claude doesn't.

**The deadline is unchanged:** 2027-01-03, about 44 h.

---

## 1. The goal, in musician terms

1. **[owner]** **A delay that follows the band's tempo.** The repeats stay
   on the beat when the band speeds up or slows down, with no tapping.
2. **[owner]** **A tremolo locked to the band.** Its pulse stays on the beat,
   not just at the right speed.
3. **[owner]** **MIDI clock out.** Other gear (delays, loopers, a DAW)
   follows the tempo the pedal hears.
4. **[Claude]** **It fails without being noticed.** Losing the beat must not
   produce an audible mistake, and the player must be able to see it
   happened. The behaviour is TODO [owner] (§3.4).

**Why a box and not a laptop** ([owner] reasoning, hci-walkthrough §7):
- Analysis-only features run just as well on a laptop.
- An effect in the signal chain is where a box wins: on the floor, worked
  with the feet, no screen, instant on.

**What's new compared with KFX:**
- **[owner]** KFX has a delay, but not one that sets its own time.
- **[owner]** KFX has no tremolo.
- **[Claude]** The new work is the tracking, plus a real-time audio path with
  analysis steering it.

## 2. Skills it develops

[Claude] mapping. Same S-numbers as plan.md §2.

| # | Skill | How the pivot shows it |
|---|---|---|
| S1 | MCU bring-up | The same board bring-up, plus two converters on one clock |
| S2 | **RTOS** | **A system that runs at two rates.** A hard-deadline audio task (per block) and a soft-deadline analysis task, with a safe one-way parameter handoff between them. Stronger than the chord plan, where nothing had a hard deadline |
| S3 | **I2S + DMA** | Input (PCM1808) **and** output (DAC), possibly full-duplex on one peripheral |
| S4 | Hardware debug | Logic-analyzer captures of I2S in/out and the timing of MIDI ticks against the beat |
| S5 | Optimisation | A cycle budget per block that is a real constraint: miss it and you hear a click |
| S6 | Algorithm → embedded C | Python beat-tracker reference; the C port matches it on a labelled set |
| S7 | Spectral DSP | Onset detection (spectral flux), tempo estimation, beat phase and prediction, plus delay and tremolo |
| S8 | Measurement | Tempo-tracking error, beat accuracy, audio round-trip latency, MIDI clock jitter, CPU headroom |
| S9 | Reliability | The audio path never glitches when analysis overruns; behaviour when the beat is lost; bypass |
| S10 | MIDI | MIDI clock (24 PPQN, real-time messages) over USB-MIDI and TRS/DIN; BLE-MIDI optional |

**Dropped from the chord plan:**
- chord naming;
- the Web Bluetooth app and sharing;
- the progression history.

**[Claude] Open:** is chord detection dropped for good, or parked for later?

---

## 3. Design

### 3.1 What each output needs from the tracker

[Claude] This sets the milestone order: each output needs one thing more
than the last.

| Output | Period | Phase | Prediction |
|---|---|---|---|
| Auto delay | ✅ | — | — |
| Tremolo | ✅ | ✅ | a little |
| MIDI clock | ✅ | ✅ | ✅ |

- **Milestone 1: auto delay.** It needs only half a tracker.
- **Milestone 2: tremolo.** It forces you to get the phase right.
- **Milestone 3: MIDI clock.** It forces prediction (a PLL-like correction
  of tempo and phase).

### 3.2 Signal path

**[owner] 2026-12-21: option B** — all digital, with a relay bypass. The
relay and the watchdog are Phase 2; for the sprint, a crash means silence.
The table below is kept as the reasoning.

This reverses the decision of 2026-12-20, that the analog thru never touches
the firmware. Pick one:

| Option | What it means | Stage trust | Analog work |
|---|---|---|---|
| **A. Analog dry, digital wet in parallel** | The dry signal stays on the existing analog thru; the DAC output (wet only) is summed back in | A crash loses only the effect | A summing/mix stage |
| **B. All digital, with relay bypass** | IN → ADC → ESP32 → DAC → OUT; the relay hard-wires IN → OUT on fault | A crash means silence until the relay drops out; also needs a watchdog | An output buffer, and the relay (Phase 2) |

| **C. Analog audio, digital control** (tremolo only) | The ESP32 makes only the tremolo's LFO (PWM), which drives an analog gain element (VCA or opto) | A crash freezes the LFO; the audio still passes | A VCA/opto stage |

**[Claude] A tremolo doesn't work in option A.** A tremolo multiplies the
whole signal (dry × gain(t)). With the dry signal always present, a wet path
can only *add* to it. To cut the level, the wet path would have to cancel
the dry signal exactly, and its few ms of latency make that comb filtering,
not cancellation. So:
- A covers the delay only, so A also needs B or C for the tremolo;
- B covers both;
- C covers the tremolo only.

**Either way:**
- The front-end input buffer from plan.md §3.1a carries over.
- **Level matching** from the DAC's line-level output down to instrument
  level is TODO [owner]. Check the DAC datasheet for its full-scale output.
- **[Claude] Latency, if you go fully digital (B):** roughly 2–3 audio blocks
  plus the converter filters. At 48 kHz, one 128-sample block = 2.7 ms.
  Measure it on Dec 26.

### 3.3 The tracker

**[owner] 2026-12-21: tempo comes from a Fourier tempogram, computed over a
trailing window.**
- Reason: it gives the beat **phase** from the same computation, and
  milestone 2 (the tremolo) needs phase.
- The period and the phase come from one fit, so they stay consistent.
- [Claude] Caveats:
  - It is biased towards *faster* octave errors (harmonics).
  - Its phase is an average over the window, so prediction and correction
    are still needed for milestone 3.

Still TODO [owner]:

Things to decide:
- the onset function;
- the tempo estimator (autocorrelation, a comb-filter bank, or something
  else);
- the tempo range, and how to deal with half- and double-tempo errors;
- how the phase gets corrected;
- how fast it is allowed to follow a change.

All of these go in the Python reference first.

### 3.4 Losing the beat

- **[owner] 2026-12-21: fade the effect out** when the beat is lost.
- **Still TODO [owner]:**
  - the fade time;
  - the confidence threshold that counts as "lost";
  - whether the effect fades back in automatically when the beat
    re-locks;
  - how the player sees it (the §3.5 proposal uses a tempo LED).

### 3.5 Controls

- **[owner]** On hand: plenty of footswitches and 3 pots.
- **[owner]** "Whatever works there."
- **[Claude] Proposal below, pending your OK.**

| Control | Function | Why |
|---|---|---|
| FS1 | Bypass, with a fade in and out | The same fade as §3.4, so the two behave the same way |
| FS2 | Effect: delay / tremolo / both | One switch, with an LED for each |
| FS3 | **Hold tempo** (press) / **tap tempo** (hold, then tap) | A manual fallback when the tracking is wrong |
| FS4 | Cycle the subdivision: ♩ → ♪. → ♪ → triplet | With your hands busy, a footswitch is easier than a knob |
| P1 | Delay mix | — |
| P2 | Delay feedback | — |
| P3 | Tremolo depth | The tremolo's rate comes from the tempo × subdivision; the shape is fixed (sine) for the sprint |
| LED | Tempo LED: blinks on the beat while locked, goes dark when the beat is lost | The feedback for §3.4: the player sees the state at a glance |

### 3.6 MIDI out

- **[owner] 2026-12-21:** USB-MIDI or BLE-MIDI for now.
- **[Claude]** Per plan.md §7.1, USB-MIDI takes the native port, and JTAG
  runs only on that port. While USB-MIDI is up, debug over the CH34x
  console, or use BLE-MIDI.

[Claude] facts:
- **USB-MIDI** (native port): goes to a laptop or a USB host.
- **TRS or 5-pin DIN:** what pedals take. It's a UART at **31,250 baud**.
  - The resistor values for a **3.3 V** sender are in the MIDI
    Association's electrical spec update, **CA-033**.
  - TRS has two wiring conventions, Type A and Type B. Check which one your
    receiving gear uses.
- **BLE-MIDI:** optional; it has the most jitter.

---

## 4. Hardware

The same board as plan.md: the Freenove ESP32-S3 N16R8 (16 MB flash, 8 MB
PSRAM).

**Memory** [Claude] arithmetic:
- A 2 s mono delay line at 48 kHz/16-bit = 192 kB, in PSRAM.
- A looper (if ever added): 96 kB/s, so 8 MB holds about 87 s.

### 4.1 Already ordered or on hand (carries over)

- ESP32-S3 ×2 and PCM1808 ×2 (arrive Dec 22).
- 1/4" jacks ×10 (Dec 23), enough for IN, OUT and spares.
- TL081CP ×3, 9 V snap, breadboard, jumpers, trim pot, resistors and caps.

### 4.2 Not yet ordered — needed for this pivot

**[owner] 2026-12-21:**
- Footswitches, pots and LEDs are on hand.
- **I2S DAC (#1): ordered.** Funsto GY-PCM5102 2-pack (Amazon.ca
  B0DQJ2RPX9, $14.59), arriving Dec 23.
  - Reviews report that the **H1L–H4L jumper labels are wrong or
    mirrored**. Trace each pad to its chip pin with a multimeter before
    trusting it.
  - Check before power-up:
    - XSMT high, or the DAC is muted;
    - FMT matches the I2S format;
    - SCK grounded, so the PLL runs from BCK.
  - FLT (normal vs low-latency filter) changes the group delay. Measure
    both.
- **MIDI out jack (#3): not ordered.** Nothing on hand receives MIDI, so the
  sprint uses **USB-MIDI only**, to a DAW synced to external MIDI clock.
  TRS/DIN waits until there's gear that receives it.
- Not needed (#6): a DAW on the laptop is the MIDI receiver.

[Claude] list. Prices are rough, CAD; check Amazon.ca for "Ships from
Amazon".

| # | Item | Qty | ~CAD | Why | Without it |
|---|---|---|---|---|---|
| 1 | **I2S DAC module** (a PCM5102A breakout is common and cheap) | 1–2 | $10–20 | **Audio out.** Nothing is heard from the pedal without it | No effect in the demo; tracker + MIDI only |
| 2 | **Momentary footswitches** (soft-touch SPST) | 2 | $10–15 | Bypass, plus tap or hold | Breadboard buttons for the demo |
| 3 | **MIDI out jack** — 3.5 mm TRS (or 1/4" TRS) **or** 5-pin DIN female | 1–2 | $5–10 | MIDI clock to pedals | USB-MIDI to a laptop only |
| 4 | **Pots, 10 kΩ linear**, with knobs | 4–5 | $10 | Mix, feedback, tremolo depth/rate, subdivision | Fixed values in firmware |
| 5 | LED + resistor (probably on hand) | 2 | $0–5 | Bypass and "locked to the beat" | Serial log |
| 6 | Something that **receives** MIDI clock: a pedal with MIDI in, or a DAW over USB | — | owned? | To show MIDI clock works | A MIDI monitor app on the laptop |
| | **Total** | | **~$35–60** | | |

**Still optional (from plan.md):**
- a logic analyzer, about $23, or use the DE1-SoC's SignalTap;
- the Phase 2 relay, needed if you pick option B in §3.2.

**Order today (Dec 21) if the effect should be in the Jan 3 demo.** The DAC
has to arrive by about Dec 26 for the full-duplex bring-up.

---

## 5. Sprint — to 2027-01-03 (~44 h)

[Claude] Proposed re-sequencing of plan.md §6. The dates and days off are
the same.

| Date | h | Work | Done when | Builds |
|---|---|---|---|---|
| **Sun Dec 21** | 5 | **Order the §4.2 parts.** Record a **beat-labelled test set**: play to a click (ground truth), deliberate speed-ups, stops and restarts, two or three feels. Python reference: spectral-flux onsets → tempo estimate | Order placed; test set on disk; tempo estimate on the clips | S7, S8 |
| Mon Dec 22 | 5 | Python: beat phase + prediction; a scoring script (tempo error; beat accuracy within a tolerance window, e.g. the standard MIR beat F-measure). **Board smoke test** (30 min) | A tracking score on your own clips; both boards flash | S7, S8, S1 |
| Tue Dec 23 | 5 | Analog front end (plan.md §3.1a input side) on the breadboard, checked with the audio interface. C port of the onset + tempo stages, built on the host, matched against Python | Clean input; the C onsets match Python | S6, S9 |
| Dec 24–25 | 0 | Off | — | — |
| Fri Dec 26 | 5 | **Full-duplex I2S bring-up:** PCM1808 in → your ring buffer → DAC out (pass-through). Logic-analyzer capture. **Measure round-trip latency** | A clean pass-through *through the device*; latency in ms | S1, S3, S4 |
| Sat Dec 27 | 0 | Off | — | — |
| Sun Dec 28 | 5 | FreeRTOS **two-rate split:** an audio task (pass-through + delay line) and an analysis task (C tracker). Cycle counts per block. **Milestone 1: auto delay** | The delay follows a tempo change | S2, S5 |
| Mon Dec 29 | 5 | **Milestone 2: tremolo** locked in phase. Lost-beat behaviour (§3.4) + LED | The tremolo stays on the beat; losing the beat is handled | S7, S9 |
| Tue Dec 30 | 5 | **Milestone 3: MIDI clock** over USB-MIDI to a DAW synced to external clock. GPIO toggle per tick, for a jitter capture | The DAW's tempo follows the band | S10, S4 |
| Dec 31–Jan 1 | 0 | Off | — | — |
| Fri Jan 2 | 5 | Measure: tempo-tracking error, beat accuracy on the device, round-trip latency, CPU headroom, MIDI jitter per transport. Fix the worst bug (debug diary) | Measured spec table | S4, S8 |
| **Sat Jan 3** | 4 | README + spec table + a demo video with a drummer or a drum track that drifts. Claim line | Pinned | all |

**Cut, in order, if behind** [Claude] proposal:
1. The tremolo: delay + MIDI clock only. (TRS/DIN MIDI is already out:
   USB-MIDI only, [owner] 2026-12-21.)
2. Audio out (if the DAC is late or broken): tracker + MIDI clock only. The
   delay goes to phase 2.

**Never cut:**
- the Python reference and the beat-labelled test set;
- on-device tracking;
- the measured tracking accuracy and latency.

**Claim line:** TODO [owner]. Write it once the numbers exist.

---

## 6. After the sprint

[Claude] Order to be decided by you.

- Relay bypass and a watchdog (§3.2 option B), then perfboard and an
  enclosure.
- Downbeat tracking, so the delay can switch presets on the 1 (T2) and
  section-aware effects (E3) become possible.
- The looper that knows the bar (E4).
- The chord detector, as another feature on the same box (if kept).
