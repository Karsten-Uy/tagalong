# sine_test

## Overview

Plays a steady sine through `driver_audio` to show that audio gets from the
firmware to the DAC output cleanly. Pass or fail is judged by ear and from the
log.

## In Scope

- `driver_audio_init` and `driver_audio_write`
- Conversion from float samples to I2S data
- Sample rate, and continuous output with no gaps between blocks
- Wiring between the ESP32-S3 and the PCM5102

## Out of scope

- Audio input (ADC)
- Effects, tempo tracking and MIDI
- Output while other tasks load the CPU
- Clipping of samples outside -1 to 1
- Measured noise, distortion or delay

## Stimulus

| Setting | Value |
|---|---|
| Signal | 440 Hz sine (A4), the same on left and right |
| Amplitude | 0.1 of full scale (-20 dBFS) |
| Sample rate | 41.667 kHz (`AUDIO_SAMPLE_RATE_HZ`) |
| Block size | 128 samples |
| Duration | Until the board is reset or reflashed |

The signal is generated in `main/main.c`; no input is needed.

## Pass Conditions

Start with the volume low, then listen for at least one minute.

- The log shows `playing 440 Hz`, with no errors or restarts after it.
- The tone is heard on both the left and right channels.
- A tuner app reads A4 (440 Hz).
- The tone is steady and clean: no clicks, gaps, buzzing or distortion.
