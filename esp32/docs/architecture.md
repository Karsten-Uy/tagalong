

# Hardware

```
guitar → LM358P op-amp ──GPIO 1──► ESP32-S3 ──I2S──► PCM5102 → out
         buffer/gain               own ADC, and      DAC
                                   runs your code
                                      └──USB──► MIDI clock to DAW
```

ESP32-S3 specs
- 2 CPU cores, 240MHz each, fast float slow double
- 512 KB internal RAM
- 8 MB PSRAM slower RAM, use for delay line

# RTOS

FreeRTOS (dual-core version, included in ESP-IDF).


## Tasks

TODO: figure out controls I want to expose

| Task | Core | Priority | Period | Deadline | Inputs | Outputs |
| ---- | ---- | -------- | ------ | -------- | ------ | ------- |
| Audio     | 1 | 20 | AUDIO_BUFFER_SAMPLES / SAMPLING_RATE | period, hard | I2S in, tempo state, control values | I2S out, samples |
| Novelty   | 0 | 10 | AUDIO_BUFFER_SAMPLES / SAMPLING_RATE | period, soft | samples, tempo measurement | tempo state, novelty |
| Controls  | 0 | 7  | 10ms | 50ms, soft | switches, pots, GUI data, etc | knob values, LED, GUI output |
| Tempogram | 0 | 5  | AUDIO_BUFFER_SAMPLES / SAMPLING_RATE * TEMPOGRAM_UPDATE_RATE | period, soft | novelty | tempo measurements |

## Code Structure

- split into apps and drivers,
  - apps interact in the high level
  - drivers interact with the hardware iteself, they are a HAL 
    - ONLY DRIVERS CAN HAVE FreeRTOS or ESP-IDF headers, with the exception of main

