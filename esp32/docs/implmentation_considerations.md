# Implementation considerations

Why the firmware is written the way it is, mostly where it differs from the
Python model (`model/tempogram.ipynb`) or from the obvious choice.

A **frame** is one novelty value (one STFT hop, 256 samples, 6.1 ms). An
**update** is one tempogram measurement (64 frames, 393 ms).

## Numbers and memory

| Decision | Why |
| --- | --- |
| `float`, not `double` | The ESP32-S3 has hardware for `float` only; `double` runs in software and is many times slower. Literals need the `f` (`60.0f`) and maths calls need the `f` versions (`floorf`), or C silently switches to `double`. `-Wdouble-promotion` warns about it |
| Time is counted in whole frames (`uint32_t`), not added up in seconds | A `float` clock loses precision as it grows, but an integer count stays exact. It wraps after 289 days, and unsigned subtraction still gives the right age across the wrap |
| Energy is summed fresh for each update, not kept as a running sum | Adding and subtracting `float`s leaves a small error that builds up. After loud playing it could hide the silence. 172 additions every 393 ms cost almost nothing |
| Fixed-size arrays, and memory allocated only at setup | `malloc` can take an unpredictable time or fail partway through a song. `tracker_create` returns `NULL` if a setting needs more room than an array has |
| Built with `-O2`, not ESP-IDF's default debug setting (`-Og`) | At `-Og`, novelty and tracker took up to 60% of a frame. The limit is 50%, to leave room for the other tasks. `-O2` alone brought it to 51% |
| Settings are checked before allocating | A `create` that refuses its settings then has nothing to free |
| Allocations up to 32 KB go to internal memory, not 16 KB (`sdkconfig.defaults`) | The novelty (25 KB) and tempogram (28 KB) were in the slower PSRAM. Moving them took the slowest frame from 51% to 32% of the time available. The total time stayed the same, so only some frames were slow: probably those after a tempogram update, which pushes the novelty's data out of the cache |

## Audio

| Decision | Why |
| --- | --- |
| 41.667 kHz, not 44.1 kHz | The DAC's clocks leak into the ESP32's own ADC. At exactly half of the ADC's rate, the leak is a steady voltage; at 44.1 kHz it is a hum near C3. The model was tuned at 44.1 kHz, so frames are 6% longer than there |
| The guitar input restarts until it is quiet | The hiss depends on when the ADC measures compared to the DAC's clocks, which differs at every start. A bad start was up to 27 dB louder |
| The hiss reduction comes after the copy for the tracker | The noise gate would hide soft playing from the tracker |
| Audio block (128) is separate from the STFT hop (256) | The block sets the delay the player hears; the hop sets how finely the tracker sees time. A 128 block gives an estimated 9 ms from input to output, against 17 ms for 256 |
| 3 DMA blocks | Each queued block adds 3.1 ms of delay, but too few leave no slack when the audio task runs late |
| `auto_clear` on | If audio is late, the output goes silent instead of repeating the last blocks as a buzz |
| Write timeout of 100 ms, not forever | Room normally frees up every 3.1 ms, so 100 ms means the output has stopped. An error is easier to find than a stuck task. Under 10 ms (one RTOS tick) would round down to no wait at all |
| `driver_audio_write` returns errors without logging them | Logging is slow, and this runs in the audio task |
| Samples are clipped, then scaled by 2147483520, not 2^31 | Full scale would overflow `int32_t`. 2147483520 is the largest `float` below 2^31 |

## Novelty

| Decision | Why |
| --- | --- |
| Our own FFT in plain C, not Espressif's esp-dsp | It also runs on a laptop, so the novelty can be tested and compared with the model. Its data layout is the one esp-dsp uses, so a faster version can replace it in one function |
| The Hann window and the FFT's cos and sin are worked out once, at setup | They never change, and `cosf` is slow |
| The hop must be a whole number of audio blocks | The window then fills exactly, with no part of a block left over. A `_Static_assert` in `app_config.h` checks it when compiling |

## Tempogram

| Decision | Why |
| --- | --- |
| It runs in its own task, below the novelty in priority | An update takes 15 ms, which is almost 3 frames. In the novelty task, those frames would be late |
| Fourier and autocorrelation (ACF) together | They make opposite mistakes: Fourier also finds double the tempo, and the ACF also finds half. Each is scaled so that its highest value is 1, or the one with the bigger numbers would decide alone |
| Only the model's "mean" way of combining them | It is the one the model was tuned with. Multiplying them would remove a tempo that only one of them finds |
| The Fourier part turns each wave a little per frame, instead of calling `cosf` and `sinf` | That would be 222,000 calls of each per update. The rounding error this adds is far too small to matter (see `model_tests`) |
| The window is moved along with `memmove`, not kept as a ring buffer | Both tempograms read the whole window many times, which is simplest and fastest when it is in order. Moving 1314 values once per update costs almost nothing |
| Tempos near a centre are favoured, with a bell curve in octaves, not in bpm (see below) | Mistakes are usually double or half, so what matters is the ratio, not the difference in bpm. 50 and 200 are both one octave from 100, so they get the same bias |
| The player's hint moves the centre of that curve, and does not set the tempo | The hint only decides between tempos that both fit the playing, such as 90 and 180. The exact tempo still comes from the audio, so a rough tap is good enough |
| A new hint also forgets the steady tempo, but keeps the window | The hold would keep the old tempo, even if it is now much less likely. The playing in the window is still right, so there is no need to wait for it to fill again |
| A steady tempo is held unless a new one is 16 times better | One odd fill should not change the tempo. A real change still gets through, because the old tempo's peak disappears |
| The exact tempo is read between bins | Bins are 1 bpm apart, but clicks at 93.5 bpm should give 93.5 |
| The phase uses the tempo of the bin, not the exact one | It was measured against that bin's wave, so it has to be moved to the centre of the window at the same tempo |
| Results describe the centre of the window, not now | The window fades out at both ends, so that is what it really measures. The tracker moves it forward to now |
| A reset empties the window, so there are no measurements until it is full again (5 s) | With only a few beats in the window, several tempos fit almost equally well, and the peak chooser then holds on to a wrong one. On 10 recordings the first lock was right 86% of the time instead of 71%, and the time spent at a wrong tempo fell from 3.6 s to 0.7 s. The cost: the beat comes back about 4 to 5 s later |
| Rounding uses `lrintf`, not `lroundf` | Half of an odd tempo falls exactly between two bins. `lrintf` and Python's `round` both choose the even one |
| In silence, scores are 0 instead of divided by the highest value | That value is 0, and 0 / 0 gives NaN |
| It has its own measurement struct, with the same fields as the tracker's | Neither component then depends on the other. `main/` copies one to the other |

How the bias works:

```
octaves = log2(bpm / centre)
bias    = exp(-(octaves / BIAS_WIDTH_OCTAVES)^2)

 1 |          *
   |        *   *
   |      *       *
   |   *             *
 0 |*___________________*__
    50       100       200  bpm
              ^ centre: BIAS_CENTRE_BPM, or the hint
```

Each tempo's score is multiplied by its bias. It is a weight, not a probability: it is 1 at the
centre and does not add up to 1, because only the comparison between tempos matters. If 90 and
180 fit the playing equally well, the centre decides:

| Centre | Bias at 90 | Bias at 180 | Chosen |
| --- | --- | --- | --- |
| 100 (no hint) | 0.91 | 0.06 | 90 |
| 175 (hint) | 0.03 | 0.99 | 180 |

## Tracker

| Decision | Why |
| --- | --- |
| `tracker_tick` and `tracker_update` are separate | The beat has to move on every frame, but measurements only come every 64. Tick keeps time; update corrects it |
| The phase is moved forward to the current frame, not to the newest frame in the window | In the model a measurement is ready instantly. On the board the tempogram takes time to compute, so it arrives a few frames late. Ignoring that would put the beat behind by the same amount (see below) |
| Phase corrections are spread over the next update's worth of frames | One big jump would make the MIDI clock uneven |
| A nudge does not wrap the phase, but a lock does | Wrapping a nudge across 0 or 1 would skip or repeat a beat. A lock is a deliberate jump, so there is no beat to protect |
| Wrapping uses `x - floorf(x)`, not `fmodf` | `fmodf` keeps the sign, so -0.25 would stay -0.25 instead of becoming 0.75. C's `%` only works on integers |
| The on/off state is decided inside `tracker_tick`, before the beat moves | Its timers count calls, so they need a steady rate even when a measurement is late. Going first means no beat goes out after the playing has stopped |
| `state` (is somebody playing?) and `active` (is there a beat?) are separate outputs | They change at different times: you can play without a beat found yet, and the beat carries on for a moment after you stop. `state` looks only at the novelty's energy, and `active` at whether the measured tempos agree. "Following you now" is both: `active` and `TRACKER_PLAYING` |
| The state machine does not stay in WARMUP until there is a beat | WARMUP only checks that the playing is real. Tempos are already collected during it, so a clear rhythm locks as soon as it ends. Waiting there for a beat would make pauses worse: WARMUP goes back to SILENT at the first quiet moment and the collected tempos are lost, while PLAYING has a lower limit and a cooldown. A longer WARMUP would delay every lock |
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
| Device settings are in `main/app_config.h`; tuned parameters are in each component's `_priv.h` | Pins and rates depend on the hardware. The tuned values came from the model and should not change with the board. Components get device settings through a config struct, so they never depend on `main/` |
| `tracker_t` is opaque, and internal headers end in `_priv.h` | Other components can only use the public functions, so the inside can change without breaking them |
| Maths used by several components is in `dsp_math`, a single header | One copy to test and fix. Something only moves there once a second component needs it |
| Each project builds only what `main` needs (`MINIMAL_BUILD`) | It roughly halves a full build. The cost is that everything `main` uses has to be listed, including `esp_psram`, or the external memory is silently off |
| No locks in the components | One task owns each and makes every call. Other tasks should get a copy of its output |

## Testing

| Decision | Why |
| --- | --- |
| Three kinds of test | Unit tests check each part, `model_tests` checks that the C matches the Python, and `integration_tests` checks what only the board can show |
| The C and Python only have to match closely, not exactly | The model uses `double` and the firmware `float` |
| The tempogram comparison allows more in the first 4 s of playing | With two beats in the window, the peak is almost flat, so rounding can move it by a bin. The tracker does not use the phase that early |
| `timing_test` checks the longest time, not the average | One late frame is enough to miss a deadline |
| Its limit is half of the time available | It runs without the audio task and the effects, which will need some of the rest |
