# timing_test

## Overview

Runs the effects, novelty, tempogram, tracker and MIDI clock on the board, and
checks that they are fast enough. If the effects are not, the sound has gaps. If
the others are not, the beat falls behind the music.

## In Scope

- The longest time that one audio block takes: delay and tremolo
- The longest time that one frame takes: novelty, tracker and MIDI clock
- The longest time that one tempogram update takes
- That they can all be created and run on the board, with the firmware's settings

## Out of scope

- Whether the tempo is right (`model_tests`)
- Running as separate tasks, or while audio is playing. The tasks can slow each
  other down a little, because both cores share the external memory
- Sending MIDI over USB, and reading or writing audio
- Memory use

## Stimulus

| Setting | Value |
|---|---|
| Signal | A short burst of noise on every beat at 100 bpm, so that the tracker has a beat to follow. Made in `main/main.c`; no input is needed |
| Block size | 128 samples |
| Effects | Both on, at the tracker's tempo. The delay switches between an eighth and a whole note every 200 frames (1.2 s), so that it crossfades each time, which is its slowest case |
| Length | 2584 frames (15 s of audio): the tempogram's 5 s window fills, the tracker locks, and then follows the beat for a few seconds |

Nothing is played, so the DAC does not need to be connected.

## Pass Conditions

The limits are half of the time available, to leave room for everything else that
runs on the same core.

| Line in the log | Time available | Limit |
|---|---|---|
| `every block` | 2902 us, one audio block | 1451 us |
| `every frame` | 5805 us, one STFT hop | 2902 us |
| `every update` | 371519 us, 64 frames | 185760 us |

- `beat followed` is at least 1 update and 1 tick. Without a beat, the tracker and
  the MIDI clock skip most of their work, so their times would mean nothing.
- The last line says `PASS`.
- There are no restarts or watchdog warnings.
