# Implementation considerations

Why the firmware is written the way it is, mostly where it differs from the
Python model (`model/tempogram.ipynb`) or from the obvious choice.

A **frame** is one novelty value (one STFT hop, 256 samples, 5.8 ms). An
**update** is one tempogram measurement (64 frames, 372 ms).

## Numbers and memory

| Decision | Why |
| --- | --- |
| `float`, not `double` | The ESP32-S3 has hardware for `float` only; `double` runs in software and is many times slower. Literals need the `f` (`60.0f`) and maths calls need the `f` versions (`floorf`), or C silently switches to `double`. `-Wdouble-promotion` warns about it |
| Time is counted in whole frames (`uint32_t`), not added up in seconds | A `float` clock loses precision as it grows, but an integer count stays exact. It wraps after 289 days, and unsigned subtraction still gives the right age across the wrap |
| Energy is summed fresh for each update, not kept as a running sum | Adding and subtracting `float`s leaves a small error that builds up. After loud playing it could hide the silence. 172 additions every 372 ms cost almost nothing |
| Fixed-size arrays, and memory allocated only at setup | `malloc` can take an unpredictable time or fail partway through a song. `tracker_create` returns `NULL` if a setting needs more room than an array has |

## Audio

| Decision | Why |
| --- | --- |
| 44.1 kHz, not 48 kHz | The model was tuned and tested at 44.1 kHz. 48 kHz would change every frame length and sound no better for guitar |
| Audio block (128) is separate from the STFT hop (256) | The block sets the delay the player hears; the hop sets how finely the tracker sees time. A 128 block gives an estimated 9 ms from input to output, against 17 ms for 256 |
| 3 DMA blocks | Each queued block adds 2.9 ms of delay, but too few leave no slack when the audio task runs late |
| `auto_clear` on | If audio is late, the output goes silent instead of repeating the last blocks as a buzz |
| Write timeout of 100 ms, not forever | Room normally frees up every 2.9 ms, so 100 ms means the output has stopped. An error is easier to find than a stuck task. Under 10 ms (one RTOS tick) would round down to no wait at all |
| `driver_audio_write` returns errors without logging them | Logging is slow, and this runs in the audio task |
| Samples are clipped, then scaled by 2147483520, not 2^31 | Full scale would overflow `int32_t`. 2147483520 is the largest `float` below 2^31 |

## Tracker

| Decision | Why |
| --- | --- |
| `tracker_tick` and `tracker_update` are separate | The beat has to move on every frame, but measurements only come every 64. Tick keeps time; update corrects it |
| The phase is moved forward to the current frame, not to the newest frame in the window | In the model a measurement is ready instantly. On the board the tempogram takes time to compute, so it arrives a few frames late. Ignoring that would put the beat behind by the same amount (see below) |
| Phase corrections are spread over the next update's worth of frames | One big jump would make the MIDI clock uneven |
| A nudge does not wrap the phase, but a lock does | Wrapping a nudge across 0 or 1 would skip or repeat a beat. A lock is a deliberate jump, so there is no beat to protect |
| Wrapping uses `x - floorf(x)`, not `fmodf` | `fmodf` keeps the sign, so -0.25 would stay -0.25 instead of becoming 0.75. C's `%` only works on integers |
| The on/off state is decided inside `tracker_tick`, before the beat moves | Its timers count calls, so they need a steady rate even when a measurement is late. Going first means no beat goes out after the playing has stopped |
| Tempos must agree with their median, not their mean | One wrong tempo pulls the mean towards itself, but hardly moves the median |

How late measurements are handled:

```
window centre        newest_frame     now (frames - 1)
     |--- centre_age_frames ---|--- late ---|
     |------------------ dt ----------------|

phase now = centre_phase + bpm / 60 * dt
```

At 120 bpm, a measurement that is 10 frames (58 ms) late would put the beat 0.12
of a cycle behind.

## Code structure

| Decision | Why |
| --- | --- |
| Only `driver_*` and `main/` use ESP-IDF or FreeRTOS headers | Everything else is plain C, so it can be tested on a laptop and compared with the model, without the board |
| Device settings are in `main/app_config.h`; tuned parameters are in `tracker_priv.h` | Pins and rates depend on the hardware. The tuned values came from the model and should not change with the board. Components get device settings through a config struct, so they never depend on `main/` |
| `tracker_t` is opaque, and internal headers end in `_priv.h` | Other components can only use the public functions, so the inside can change without breaking them |
| No locks in the tracker | One task owns it and makes every call. Other tasks should get a copy of its output |
