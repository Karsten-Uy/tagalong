# Environment Description

Model tests check that the C code gives the same results as the Python model in
`model/tempogram.ipynb` and `model/fx.ipynb`. Both get exactly the same input, and
their outputs are compared on every frame, or on every sample for `fx`. They run on a computer, not the board.

| Part | Used here |
|---|---|
| Python | 3.9 or newer, with `numpy` |
| C compiler | `gcc`: `winget install --id BrechtSanders.WinLibs.POSIX.UCRT --exact` |
| Model | The classes and parameters are read from the notebook, so save it before running a test |
| Code under test | The components in `src/components`, with the settings from `src/main/app_config.h` |

## Running a test

From `esp32/`:

```
make model_tests/fx
make model_tests/midi_clock
make model_tests/novelty
make model_tests/tempogram
make model_tests/tracker
```

`make model_tests` runs all of them. Run them after changing the logic or a
parameter in either the notebook or the C.

## Tests

| Folder | Compares | Input |
|---|---|---|
| `fx` | Every tuned setting, then each output sample of the delay and the tremolo (within 0.001) | Made-up notes, with 6 sets of settings for the delay and 4 for the tremolo, most of them changing while it plays |
| `midi_clock` | Starts and Stops (exactly), then the time of each tick (within 0.01 ms) | 4 made-up songs with phase corrections, re-locks and a pause |
| `novelty` | Every tuned setting, then each novelty value (within 0.001; peaks are 20 to 200) | 5 s each of made-up notes and three recordings from `data/wav`. Recordings that are not there are skipped, as that folder is not in git |
| `tempogram` | Every tuned setting, then each measurement: frame (exactly), phase (within 0.001 cycles), tempo (within 0.01 bpm) | A made-up song with a tempo change and a pause, and up to 40 s each of three recordings from `data/wav` |
| `tracker` | Every tuned setting, then state, beats and locks (exactly), phase (within 0.001 cycles), tempo (within 0.01 bpm) | 4 made-up songs with drift, a tempo change, a pause and wrong measurements |

Small differences are normal: the notebook uses `double` and the C uses `float`.

If a test fails, look at the first frame that differs. The later ones are
usually a result of it.

**Not covered by `fx`:**
- The delay while its time glides after a small tempo change. Crossfades are compared. A `float` that large cannot hold
  steps of exactly 0.01, so the C glides at a slightly different speed.
  `ut_fx_delay.c` tests the glide instead, and the sound is compared again after it.
- The note each effect starts with. The C can have its own, so every scenario sets it.

**Not covered by `tempogram`:**
- `PEAK_OCTAVE_RATIOS`, `REFINE_MAX_CLIMB`, `REFINE_MAX_DELTA` and
  `COMBINE_MIN_MAX`. The notebook has these numbers in its code, so check them
  by hand if you change them.

**Not covered by `tracker`:**
- `GATE_RATIOS`. The notebook has these numbers in its code, so check them by
  hand if you change them.
- Measurements that arrive late. The notebook never has them, so
  `ut_tracker.c` tests them instead.

## Adding a test

Any folder here with a `compare.py` can be run the same way. `notebook.py` loads
the Python side, `c_driver.py` builds and runs the C side, and `settings.py`
compares the settings.
