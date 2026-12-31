# Plan: the controls on the real pedal

Moves what `make esp32/pedal_sim` does onto the board.

- **What each control does:** [plan-tempo-pedal.md §3.5](plan-tempo-pedal.md). Not repeated here.
- **Which wire goes where:** [wiring.md, stage 3](../esp32/docs/wiring.md).
- **The reference:** [controls.py](../esp32/pedal_sim/controls.py) for the logic and
  [engine.c](../esp32/pedal_sim/engine.c) for the audio. If the board and the simulator
  disagree, the simulator is right.

**Pins:** it fits. The guitar and controls need 19 of the 22 free pins; GPIO 8, 21 and 48 are left
over.

## What gets built

| Piece | Kind | Job | From the simulator |
|---|---|---|---|
| `beat_clock` | component, plain C | Chooses the tempo: tracked, held, or starting. Keeps the beat going when there is nothing to follow | engine.c uses this component |
| `click` | component, plain C | Makes the click and adds it to the sound | `make_click` in engine.c |
| `controls` | component, plain C | What the knobs, switches and lights mean | controls.py |
| `driver_control` | driver | Reads the pots, switches and small buttons; sets the LEDs | the window |
| `driver_display` | driver | Writes 4 characters to the TM1637 | the window |
| `task_controls.c` | task, core 0, priority 7, every 10 ms | Connects the two drivers, `controls` and the other tasks | `refresh` in gui.py |

## How the tasks connect

```
 controls task ──settings (only the newest)──> audio task, novelty task

 audio task ──blocks──> novelty task: novelty → tracker → beat_clock ──> MIDI clock
                                                              │
                                                              └──tempo, beat──> audio task, controls task

 audio task ──peak (atomic)──> controls task
```

**The beat clock runs in the novelty task, not in the audio task.** The MIDI
clock is already there, so it can follow a held tempo too, and the effects read one beat from
one place, as they do now.

Changes to the links in `tasks.h`:

| Link | Holds | Written by | Read by |
|---|---|---|---|
| `settings` (new) | Newest settings: mix, feedback, depth, note, delay, tremolo and click on/off, click level, held, held and starting BPM, `tap_count` | controls task, `xQueueOverwrite` | audio and novelty, `xQueuePeek` |
| `tempo` (as it is) | The tracker's output | novelty task | controls task |
| `beat` (new) | The `beat_clock` output: the beat that the effects use. Still to add: a frame number | novelty task | audio, controls task |
| `peak` (new) | Loudest input sample since the last look, an atomic integer | audio task raises it | controls task reads it and sets it back to 0 |

- `tap_count` goes up by one at each tap that sets the beat. A counter cannot be missed or used
  twice, as a "tapped" flag could be.
- The frame number does the same for beats. The audio task can read the same frame twice, and
  must click only once. It also replaces the `last_phase` check in `task_audio.c`.

## Steps

As before: Claude sets up the API and stubs, you write the logic, Claude writes the tests.

### 1. Wiring and `driver_control`

Wire one group at a time, in the order of wiring.md, and check each before the next.

1. **Pins:** in `app_config.h`, done. The display's pins, GPIO 9 and 7, come with step 6.
2. **Pots:** ADC "oneshot" driver, 12 dB, with calibration to millivolts. Average 8
   reads, then divide by `CONTROLS_POT_FULL_MV` to get a turn from 0 to 1.
3. **Small buttons:** the same ADC. Turn the voltage into a button with the limits in
   wiring.md, and believe it only after 3 equal reads in a row, because a press passes through
   other buttons' voltages.
4. **Footswitches:** inputs with the internal pull-up, so pressed reads 0. Act on the first
   change, then ignore the switch for 30 ms while it bounces.
5. **LEDs:** the PWM driver (LEDC) for all seven, so that each can have any brightness. Only the
   beat LED needs it, but one way for all is simpler, and there are 8 channels.

**Done when** `make integration_tests/controls_test` prints every pot from 0.00 to 1.00, prints
each press exactly once, and lights the LEDs one by one.

### 2. `beat_clock`

Called once per frame, right after `tracker_tick`.

| Situation | BPM | Phase |
|---|---|---|
| Held | held BPM | its own, moving by `bpm / 60 * frame_sec` per frame |
| Following (tracker active, not held) | tracked | tracked; also copied into its own |
| Neither | starting BPM | its own |
| `tap_count` changed | – | its own goes to 0: the tap is the beat |

- Copying the tracked phase while following is what lets Hold carry on without a jump.
- After `tracker_update` corrects the beat, pass that correction on, but only while following.
- When the beat jumps (a tap, or the tracker taking over), call `midi_clock_relock`.
- A `float` is accurate enough: at most 0.01 beats off after 10 minutes (`test_keeps_time`).

**Done:** the unit tests pass, and `engine.c` uses this component instead of its own copy, so
the simulator plays the firmware's code. Connecting it to `task_novelty.c` is part of step 4.

### 3. `controls`

Port controls.py class by class, with the same names and numbers. No hardware, no ESP-IDF.

| Python | Note for C |
|---|---|
| `Tempo` | Tap / Hold and the BPM buttons. The most logic, so do it first |
| `PeakHold`, `SettledTempo` | Python keeps a growing list. Use a fixed array with one value per 100 ms: 20 and 80 values |
| `HoldSwitch`, `RepeatButton`, `knob`, `mix`, `feedback`, `note_index`, `click_level`, `drift`, `DriftLights`, `beat_light` | Straight across. `Tempo` uses `HoldSwitch` for its long press |
| `locked` | Not ported: it is only `active && state == TRACKER_PLAYING`, which `task_controls.c` can write itself |

Four files in one component: `controls_buttons`, `controls_tempo`, `controls_knobs`, `controls_status`.
Times are whole milliseconds, because a `float` of seconds gets too coarse after a day.

**Done when** every test in `test_controls.py` also passes in C.

### 4. `task_controls.c` and the links

Every 10 ms: read the driver, run `controls`, overwrite the `settings` link, set the LEDs.

- **Audio task:** peek at the link before each block and call the setters. They already smooth
  every change, so nothing can click.
- **At power-on** both effects are off. Set them off and then call `fx_delay_reset`, or the
  delay is heard for a moment while it fades out.
- **MIDI clock:** pass it `active = held || following`.

**Done when** you can play the clip in flash and use Delay, Tremolo, all knobs and Tap / Hold,
and the three dropped / failed counts in the log stay 0.

### 5. `click`

- Only click while `held || following`, the same rule as for the MIDI clock. At the starting tempo
  it stays silent, even when it is on.
- On a new frame with a beat in it, work out from the phase how long ago the beat was, and start
  the click a fixed time after it. A fixed delay keeps the clicks even, as in `midi_clock`.
- Make the click once at start-up into an array and play it back. `expf` and `sinf` for every
  sample would be wasted time in the audio task.
- Add it after the tremolo, or the tremolo would change its volume.

**Done when** the clicks are even in a recording of the output, and `timing_test` still passes
with the click in it.

### 6. `driver_display`

- The TM1637 has its own two-wire protocol. It looks like I2C but has no address, so the I2C
  driver cannot be used; switch the two pins by hand.
- Start slowly, at about 5 kHz: some modules have capacitors on both lines.
- Write only when the text changes.

**Done when** it shows `120` blinking at power-on, then the tracked BPM.

### 7. The box

Only after everything works on the breadboard. The checks are in §3.5, "Before cutting the box".

## Suggested days

The live input matters more than the last few controls: without it, this is a pedal that you
cannot plug a guitar into.

| Day | Work |
|---|---|
| Mon Dec 28 | Step 1, then step 2 |
| Tue Dec 29 | Steps 3 and 4 |
| Wed Dec 30 | **PCM1808 input first** (wiring stage 2), then step 5 |
| Sat Jan 2 | Measurements. Step 6, if the display is here |
| Sun Jan 3 | README and demo video. A breadboard is fine for it |

**If time runs out, cut in this order:**
1. the box;
2. the slower and faster LEDs;
3. the display (the log shows the BPM);
4. the small buttons (volume and starting BPM stay at 5 and 120);
5. the click.

## Still to get

- [x] TM1637 display, 4 digits. On hand
- [ ] 5 small push buttons, 6 mm. Check whether you have them
- [ ] Resistors: 1 × 1 kΩ, 1 × 2 kΩ, 1 × 5.1 kΩ, 2 × 10 kΩ, 1 × 20 kΩ, and for the LEDs
      5 × 100 Ω and 2 × 330 Ω
- [ ] 5 × 100 nF capacitors, on top of those in the front end

## To decide

**Should the MIDI clock follow a held tempo?** This plan says yes: what you hear and what a DAW
gets then always agree. It still stops when there is no beat and nothing is held, as it does
now. To change it, change the one `active` line in step 4.
