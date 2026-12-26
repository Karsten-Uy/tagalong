# timing_test

## Overview

Runs the novelty, tempogram and tracker together on the board, and checks that
they are fast enough. If they are not, the beat falls behind the music.

## In Scope

- The longest time that one frame takes: novelty and tracker
- The longest time that one tempogram update takes
- That the three can be created and run on the board, with the firmware's settings

## Out of scope

- Whether the tempo is right (`model_tests`)
- Running as separate tasks, or while audio is playing
- Memory use

## Stimulus

| Setting | Value |
|---|---|
| Signal | A short burst of noise on every beat at 100 bpm, so that the tracker has a beat to follow. Made in `main/main.c`; no input is needed |
| Block size | 128 samples |
| Length | 2584 frames (15 s of audio): the tempogram's 8 s window fills, the tracker locks, and then follows the beat for a few seconds |

Nothing is played, so the DAC does not need to be connected.

## Pass Conditions

The limits are half of the time available, to leave room for the audio task and
the effects.

| Line in the log | Time available | Limit |
|---|---|---|
| `every frame` | 5805 us, one STFT hop | 2902 us |
| `every update` | 371519 us, 64 frames | 185760 us |

- `beat followed` is at least 1 update. Without a beat, the tracker skips most of
  its work, so its time would mean nothing.
- The last line says `PASS`.
- There are no restarts or watchdog warnings.
