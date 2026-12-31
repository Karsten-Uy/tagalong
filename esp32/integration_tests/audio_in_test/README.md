# audio_in_test

## Overview

Plays the guitar through the ESP32's own ADC straight to the DAC, to hear whether that ADC is good
enough to use in place of the PCM1808. There are no effects and no tempo tracking.

The guitar needs all of ADC1, so the pots and small buttons have to move to ADC2. This test reads one
knob there, as often as the pedal reads all of them, to see if both ADCs work at once.

## Wiring

The guitar input circuit from [the wiring guide](../../docs/wiring.md), with pin 7 of the op-amp
connected like this, **without** the 1 µF capacitor:

```
op-amp pin 7 ──[ 1 kΩ ]──┬── GPIO 1
                         └──[ 10 nF ]── GND      (marked 103; optional)
```

The DAC is wired as usual. The knob is the Mix pot, on GPIO 11.

Pin 7 must rest at 1.5 to 1.9 V, and never go above 3.3 V.

## Out of scope

- The PCM1808
- The other pots and the small buttons

## Pass Conditions

Start with the volume low.

- The log shows a level about once a second, and `failed reads` stays 0.
- The guitar is heard, with no buzzing or gaps. A rare click is a known limit: the ADC and the DAC
  do not run at exactly matched rates.
- The knob reads near 0 mV at one end and `CONTROLS_POT_FULL_MV` at the other, changes smoothly, and
  its `failed reads` stays 0.
- `CLIPPING` does not show on the hardest strum. If it does, turn the trim pot down.
- The test plays two setups in turn, with a restart in between: with the ADC started once, and with
  the ADC started again and again until the hiss is low. Keep the strings muted until the setup's
  name shows. `Hiss of each start` shows how much it differs. In setup 2, `hiss` with muted strings
  is always close to the best start.
- `hiss` is the level above the guitar's range. Ignore it in a second that says `CLIPPING`.
- With the noise gate, muted strings are silent and notes fade out naturally.
- The hiss with the strings muted is acceptable. The `average` level then is the noise level: the
  lower (more negative), the better.
