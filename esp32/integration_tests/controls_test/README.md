# controls_test

## Overview

Prints every knob and press, and lights every LED, to check `driver_controls` and
the wiring together. Pass or fail is judged by eye, from the pedal and the log.

## In Scope

- `driver_controls_init`, `driver_controls_read` and `driver_controls_set_led`
- Wiring of the pots, footswitches, small buttons and LEDs
- How long one read takes

## Out of scope

- What the controls mean: tapping a tempo, holding, notes
- The display
- Sound, and the load from the other tasks

## Stimulus

Wire one group at a time, as in [stage 3 of the wiring guide](../../docs/wiring.md).
The footswitches and LEDs work straight away. For the others, first set what is
wired at the top of `main/main.c`:

| Setting | Value |
|---|---|
| `WIRED_POTS` | How many pots are wired, 0 to 4, in the order Mix, Repeats, Depth, Note |
| `WIRED_BUTTONS` | 1 once the small buttons and their 10 kΩ resistor are there |

Then press every switch and button about 20 times, some quickly and some slowly, and
turn every pot from one end to the other.

## Pass Conditions

- At the start, the LEDs light one at a time for half a second, in the order of the log.
- Each press prints one `down` and one `up`, and the press count is right after 20 presses.
- A footswitch lights an LED while it is down: Delay, Tremolo, Hold (for Tap / Hold) and
  Locked (for Click).
- Each pot goes from 0.00 to 1.00, up when turned right, and does not print while nobody
  touches it. The Beat LED gets brighter with Mix.
- Each small button prints its own name, then `none`, and never another button's name.
- The longest read is under 5000 us, half of the 10 ms between two reads.

If a pot stops below 0.98, measure the voltage on its middle leg when it is fully right,
and put that in `CONTROLS_POT_FULL_MV` in `app_config.h`.
