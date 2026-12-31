# display_test

## Overview

Shows every text that the pedal uses on the TM1637, to check `driver_display` and the
wiring together. Pass or fail is judged by eye, from the display and the log.

## In Scope

- `driver_display_init` and `driver_display_show`
- Wiring of the display
- How long one text takes to send

## Out of scope

- When the pedal shows which text
- The load from the other tasks

## Stimulus

Wire the display as in [the wiring guide](../../docs/wiring.md), with VCC at **3.3 V**. Then
run the test and watch. It repeats forever.

## Pass Conditions

- `init` and every text print `ESP_OK`.
- The display shows the same text as the log. Short ones are on the right.
- `""` clears the display.
- The second `120` is much quicker than the first.
- `12345` prints `ESP_ERR_INVALID_ARG`, and the display does not change.
- The count from 60 to 220 has no wrong or flickering digits.

If everything prints `ESP_ERR_NOT_FOUND`, the display does not answer: check VCC, GND, and that
CLK and DIO are not swapped.
