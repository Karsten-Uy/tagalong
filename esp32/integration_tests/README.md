# Environment Description

Integration tests run on the real board. They check the firmware's drivers
together with the hardware, and that the signal processing is fast enough. Each
folder here is its own small ESP-IDF project.

| Part | Used here |
|---|---|
| Board | Freenove ESP32-S3 N16R8, connected by its UART USB port |
| Audio output | PCM5102 DAC, wired as in [stage 1 of the wiring guide](../docs/wiring.md) |
| Listening | A powered speaker on the DAC line output. It cannot drive headphones directly |
| Software | ESP-IDF v6.1.1 |
| Code under test | The components in `src/components` |
| Settings | Pins and audio settings from `src/main/app_config.h`, board settings from `src/sdkconfig.defaults` |

## Tests

| Folder | Checks | Needs |
|---|---|---|
| `sine_test` | Clean audio from the firmware to the DAC output | DAC and speaker |
| `audio_in_test` | How good the ESP32's own ADC sounds, and if a knob can be read at the same time | DAC, speaker, the guitar input circuit and one pot |
| `controls_test` | The pots, footswitches, small buttons and LEDs | The controls, as far as they are wired |
| `timing_test` | The effects, novelty, tempogram, tracker and MIDI clock are fast enough | Only the board |

## Running a test

From `esp32/`:

```
make integration_tests/sine_test
```

This builds the test, flashes it and shows its log. It replaces the firmware on
the board; `make run` puts the firmware back. If the board is not on COM5, add
`PORT=COM7` (`make ports` lists the ports).

Any folder here with a `CMakeLists.txt` can be run the same way.
