# autoMD — HCI walkthrough notes

Notes from an interview-style cognitive walkthrough, 2026-12-21. Companion to
[plan.md](plan.md).

**Attribution.** Every point is tagged:
- **[owner]** — your decision or answer;
- **[Claude]** — raised by Claude in the interview, not decided.

Anything you'll claim or defend should be in **[owner]** lines, in your own
words.

---

## 1. The problem

- **[owner]** As MD, I repeat myself a lot. The goal is that bandmates can
  look at the record after one pass instead of asking me again.
- **[owner]** What gets repeated is mostly **chords**.
- **[owner]** I play guitar or bass, so I have no free hand.
- **[Claude]** MDs also repeat form, cues, feel ("lay out in verse 2") and
  "which version we agreed on." Chord detection covers only the chords. The
  rest is unaddressed (see §6 ideas R5, R6).

## 2. The task walked through

> You teach a new song in pieces. You play a progression a few times. The
> bassist reads it off their phone and joins in. You change a chord, and they
> follow.

| # | Who | Action | Answer / decision | Open |
|---|---|---|---|---|
| A1 | MD | Plug in; the device starts listening | — | — |
| A2 | Bassist | Open the link and connect | **[owner]** Via the web app | **[Claude]** Feedback: a blank screen looks the same whether it's connected and waiting, still listening, or a dead link |
| A3 | MD | Play the progression 2–3 times | **[owner]** Taught in pieces; meant to be dynamic | — |
| A4 | System | Decide it's locked in; show it | **[owner]** The system decides (mode 1) or the MD confirms (mode 2); see §3 | **[Claude]** How do you tell teaching from noodling? |
| A5 | Bassist | Glance down mid-groove | **[owner]** Shows the loop; players track their own place | — |
| A6 | MD | Change one chord | — | — |
| A7 | Bassist | Notice it changed | **[owner]** The screen updates after the progression locks in again | **[Claude]** For 2–3 passes the screen shows the old loop. Show "changing…"? Show what changed (idea 5)? |

## 3. Decisions

- **[owner]** **When bandmates read it:** mid-song, while playing, after a
  progression is locked in.
- **[owner]** **Where they read it:** a web app on their phones.
- **[owner]** **How it reaches them:** the laptop broadcasts it. That avoids
  iOS Safari's missing Web Bluetooth.
- **[owner]** **What they see:** Nashville numbers by default, with letter
  names as an option.
- **[owner]** **The key:** set manually by the MD, by hand or spoken.
- **[owner]** **There is a switch between two modes:**
  - **Mode 1 (auto):** the system decides when a progression is locked in and
    publishes it.
  - **Mode 2 (confirm):** the system proposes, and the MD confirms before it
    is published.

## 4. Open questions

- **[Claude]** **Switching modes:** how does the MD switch between modes 1
  and 2 with busy hands? Which mode is the default at power-on?
- **[Claude]** **Mode 2 with no input:** if the MD never presses anything,
  does the proposal wait for a confirm ("hold") or publish unless cancelled
  ("veto")?
- **[Claude]** **Speaking the key:** that needs a mic and speech recognition.
  Setting it by hand doesn't.
- **[Claude]** **Why the ESP32 and not laptop + audio interface?** Latency
  doesn't hold up as the reason.
  - The screen waits 20–30 s for a lock (2–3 passes of ~10 s at 100 bpm).
  - Detection itself is tens of ms, on either platform.
  - Lead to explore: in mode 2, where the MD's foot is and what's already on
    the floor.
- **[Claude]** **Metrics that match the goal:** these may matter more than
  strum-to-display latency:
  - passes-to-lock;
  - false-lock rate;
  - correct on first lock.

## 5. Interaction ideas explored

All **[Claude]**. **[owner]** picked 1 + 2 with a mode switch.

| # | Idea | Analysis it implies | Main cost |
|---|---|---|---|
| 1 | Live follower: publishes on repeat | Causal: chroma + smoothing, repetition detection | Gap while it re-locks; false locks |
| 2 | Propose, then confirm | Same as 1 | One foot action per section |
| 3 | Teach mode vs play mode | Same, gated by mode | A switch to remember |
| 4 | Analyze the whole take afterwards | Non-causal: HMM/Viterbi over the take | Fits between passes, not mid-song |
| 5 | Show what changed ("bar 4: 4 → 2m") | Compare locked progressions | Display design |
| 6 | Chords plus a short audio clip | None on the device; the laptop stores the audio | Storage, playback UI |
| 7 | Commands played on the instrument (harmonic = new section) | A gesture detector | False triggers |

**Repetition detection, in general:**
- A self-similarity matrix of bars shows repeats as diagonal stripes.
- Or use autocorrelation on the chord-symbol sequence to find the loop
  period.
- On bass, use the root sequence instead of chords.

## 6. More radical ideas

All **[Claude]**, nothing decided.

- **R1: No screen, only cues in the ear.** The laptop speaks the next number
  into the band's in-ears a beat before each change ("four… two minor…"). It
  is eyes-free, like the guide cues worship and touring bands run from
  Ableton. It needs beat tracking, and a band that uses in-ears.
- **R2: A teleprompter that looks ahead.** Once a loop is locked, the system
  knows what comes next. It shows the *next* chord, coming up, instead of the
  loop. That turns "remember it" into "follow it," and needs beat position.
- **R3: Commands from the guitar's motion.** Musicians already cue endings by
  lifting the guitar neck. An IMU on the headstock could read a neck lift as
  "confirm" (mode 2) or "new section."
  - Pros: it reuses a gesture the band already knows, and it isn't your foot
    or your hands.
  - Risk: you move while playing.
- **R4: Ambient colour light.** A light bar on stage shows the chord's
  function as a colour (1 = blue, 4 = green, 5 = red). Players see it
  without looking straight at it (peripheral vision) and with no reading.
  Coarse, but no phones.
- **R5: Captures what you say, not just what you play.** A mic records the
  MD's spoken notes between passes, transcribes them, and attaches them to
  the locked progression ("lay out verse 2"). It attacks the non-chord
  repetition from §1.
- **R6: Remembers songs across weeks.** It recognizes "this is the song from
  last Tuesday" and loads its chart, with versions, so "which version did we
  agree on" has an answer. The plan already sketches this as "song-ish
  recall" (§3.5).
- **R7: The bandmate's phone checks them.** Each phone's mic listens to that
  player and marks green or red against the locked root. Bandmates get
  feedback without asking the MD. No extra hardware, but it's a noisy room.
- **R8: Many boxes, and the MD sees who's off.** Each player has a box (plan
  §3.6, multi-device). The MD's view shows who disagrees with the locked
  progression, so the MD corrects one person instead of the room.
- **R9: Seen receipts.** The MD sees "bassist has seen v2." That replaces the
  glance-and-nod check, so you don't repeat a change to someone who already
  got it.
- **R10: The design to beat — no device at all.** A laptop with an audio
  interface, or a phone mic, does everything. Any design has to show why it
  beats this baseline (see the ESP32 question in §4).

---

## 7. Pivot: a pedal for time-based effects that follows the band

### How we got here

- **[owner]** Open to a different problem: it has to be actually useful
  *and* cover the core competencies.
- **[owner]** Analysis-only ideas (tempo follower, section switching,
  dynamics follower) could all run on a laptop, with no real benefit from the
  box.
- **[Claude]** The box clearly wins only in the signal chain, as a pedal:
  floor, feet, no screen, instant on. The analysis should *drive* an effect,
  so it isn't KFX ported to a new chip.
- **[owner]** No T9 (the pocket analyzer).

### Picks

- **[owner]** **E1: a delay that follows the band's tempo.** KFX has a
  delay, but not one that sets its own time.
- **[owner]** **E2: a tremolo locked to the band's tempo.** KFX has no
  tremolo.
- **[owner]** **MIDI out as well (T1):** the detected tempo goes out as MIDI
  clock.
- **[owner]** The looper (E4): asked whether it fits in memory; not yet
  picked.

### Memory check

- At 48 kHz, 16-bit, mono, the rate is 96 kB/s. 8 MB of PSRAM holds about
  87 s.
- An 8-bar loop at 100 bpm is 19.2 s, and a 2 s delay line is 192 kB.

### Open

- **[Claude]** **Losing the beat:** what does the pedal do then (hold the
  tempo, drift back to a default, mute)? How does the player see it?
- **[Claude]** **Hardware not yet ordered:**
  - an I2S DAC and an output stage;
  - a footswitch;
  - a MIDI out jack (TRS or DIN; a UART at 31,250 baud);
  - later, the relay bypass.
- **[Claude]** **Firmware on the signal path** reverses the 2026-12-20
  decision that the analog thru never touches the firmware. Either keep the
  dry path analog and run the effect in parallel, or go digital with a relay
  bypass and a watchdog.
- **[Claude]** **plan.md still describes the chord-naming device.** Sections
  that change if the pivot holds:
  - §1 goals;
  - §3.2 the detector;
  - §6 Dec 21–22: the Python reference becomes a beat tracker, and the test
    set needs beat labels;
  - §6 the claim line;
  - §7 parts.
- **[Claude]** **Chord detection:** dropped, or kept for later?
