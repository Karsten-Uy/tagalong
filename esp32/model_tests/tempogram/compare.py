"""Compares the C tempogram with streamTempogram in model/tempogram.ipynb, on every measurement.

From esp32/:  make model_tests/tempogram
"""

import math
import sys
import wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import c_driver
from notebook import NOTEBOOK, Notebook
from settings import compare_settings

SECONDS = 40        # of each recording, at most; the notebook side is slow
PHASE_LIMIT = 1e-3  # cycles; the notebook uses double and the C uses float
BPM_LIMIT = 1e-2

# In WARMUP the window holds only a few beats, so the Fourier peak is wide and almost flat
# at the top, and rounding can move it to the next bin. The tracker does not use the phase
# then, and only needs the tempos to agree within 2%
WARMUP_BPM_LIMIT = 0.5

CLIP_FOLDER = NOTEBOOK.parents[1] / "data" / "wav"
MADE_UP = "made-up song"
CLIPS = ["72_bpm_mixed_song.wav", "93_pause_120_ag.wav", "121_bpm_rushing_ag.wav"]

FRAME, AGE, PHASE, BPM, STATE = range(5)  # columns; STATE is only in the notebook's rows

# Each setting's name in C and in the notebook
APP_SETTINGS = {
    "AUDIO_SAMPLE_RATE_HZ": "Fs",
    "STFT_HOP_SAMPLES": "H",
    "TEMPOGRAM_UPDATE_FRAMES": "tempogram_update",
    "TEMPO_MIN_BPM": "tempo_min",
    "TEMPO_MAX_BPM": "tempo_max",
}
TEMPOGRAM_SETTINGS = {
    "WINDOW_SEC": "W_sec",
    "TEMPO_STEP_BPM": "tempo_step",
    "BIAS_CENTRE_BPM": "tempogram_bias_mean",
    "BIAS_WIDTH_OCTAVES": "tempogram_bias_std",
    "PEAK_KEEP_FRAC": "tempo_peak_keep_frac",
    "PEAK_MAX_COUNT": "tempo_max_peaks",
    "PEAK_SEARCH_BINS": "tempo_bin_search_radius",
    "PEAK_SWITCH_MARGIN": "tempo_switch_margin",
    "HOLD_GAIN": "tempo_hold_gain",
    "HOLD_TOL": "tempo_hold_tol",
    "HOLD_MIN_UPDATES": "tempo_hold_min_age",
}
C_ONLY = {
    "WINDOW_MAX_FRAMES", "TEMPO_MAX_BINS", "ACF_MAX_LAGS",  # array sizes
    # Numbers that the notebook has in its code
    "PEAK_OCTAVE_RATIOS", "REFINE_MAX_CLIMB", "REFINE_MAX_DELTA", "COMBINE_MIN_MAX",
}


def make_song(frame_sec):
    """60 s of made-up novelty: 100 bpm, then 131, a pause, then 88, with a weaker off-beat."""
    rng = np.random.default_rng(0)
    t = np.arange(int(60 / frame_sec)) * frame_sec
    bpm = np.where(t < 18, 100, np.where(t < 38, 131, 88))
    phase = np.cumsum(bpm / 60 * frame_sec)
    playing = (t > 1) & ((t < 34) | (t > 42))
    novelty = 0.02 * rng.random(len(t))
    for offset, height in ((0, 60), (0.5, 25)):
        from_beat = (phase + offset + 0.5) % 1 - 0.5
        novelty += playing * height * np.exp(-(from_beat / 0.02) ** 2) * rng.uniform(0.5, 1.3, len(t))
    return novelty.astype(np.float32)


def read_novelty(exe, path, rate):
    """The novelty of a 16-bit wav file. From the C novelty, which has its own model test."""
    with wave.open(str(path)) as f:
        if f.getframerate() != rate or f.getsampwidth() != 2:
            sys.exit(f"{path.name} must be 16-bit, at {rate} Hz")
        data = np.frombuffer(f.readframes(SECONDS * rate), dtype="<i2").reshape(-1, f.getnchannels())
    audio = (data.mean(axis=1) / 32768).astype(np.float32)
    lines = [str(len(audio)), *(f"{x:.9g}" for x in audio)]
    return c_driver.run(exe, "\n".join(lines))[:, 0].astype(np.float32)


def run_notebook(nb, novelty):
    """The same steps as the notebook's runner cell, from the novelty on.

    Returns the measurements, the state at each one, and for each frame whether the
    tempogram was reset."""
    fsm = nb.create("enable_fsm", "enableFSM")
    energy = nb.create("gate_energy", "streamShortEnergy")
    tempogram = nb.create("tempogram", "streamTempogram")

    rows, resets = [], np.zeros(len(novelty), dtype=int)
    for k, value in enumerate(novelty):
        now_energy = energy.process(float(value))
        if k % nb["tempogram_update"] == 0:
            fsm.process_event(now_energy)
            if fsm.get_state() == nb["Status"].SILENT:
                tempogram.reset_hold()
                tempogram.clear_window()
                resets[k] = 1
        meas = tempogram.process(float(value))
        if meas is not None:
            rows.append((meas.newest_frame, meas.newest_frame - meas.centre_frame,
                         meas.phase_centre_rad / (2 * math.pi), meas.bpm, fsm.get_state().name))
    states = np.array([row[STATE] for row in rows])
    return np.array([row[:STATE] for row in rows]), states, resets


def run_c(exe, novelty, resets):
    lines = [str(len(novelty)), *(f"{x:.9g} {r}" for x, r in zip(novelty, resets))]
    return c_driver.run(exe, "\n".join(lines))


def compare(name, model, c, states, resets, frame_sec):
    """Returns whether they match, and the text to print."""
    if len(model) != len(c):
        return False, f"{name}: FAIL  {len(model)} measurements in the notebook, {len(c)} in C"

    phase_off = np.abs((c[:, PHASE] - model[:, PHASE] + 0.5) % 1 - 0.5)
    bpm_off = np.abs(c[:, BPM] - model[:, BPM])
    silent, warmup = states == "SILENT", states == "WARMUP"
    strict = ~silent & ~warmup  # nothing uses a measurement while SILENT
    wrong = {
        "frame": c[:, FRAME] != model[:, FRAME],
        "centre age": c[:, AGE] != model[:, AGE],
        "phase": strict & ~(phase_off <= PHASE_LIMIT),
        "bpm": ~silent & ~(bpm_off <= np.where(warmup, WARMUP_BPM_LIMIT, BPM_LIMIT)),
    }
    differs = np.any(list(wrong.values()), axis=0)
    if not strict.any():
        return False, f"{name}: FAIL  never PLAYING, so nothing was compared"
    if not differs.any():
        return True, (f"{name}: PASS  {len(model)} measurements, {strict.sum()} of them strict, "
                      f"{resets.sum()} resets, phase within {phase_off[strict].max():.1e} cycles, "
                      f"tempo within {bpm_off[strict].max():.1e} bpm")

    first = int(np.argmax(differs))
    lines = [f"{name}: FAIL  {int(differs.sum())} measurements differ. The first is at frame "
             f"{model[first, FRAME]:.0f} ({model[first, FRAME] * frame_sec:.2f} s, {states[first]}), in: "
             f"{', '.join(k for k, v in wrong.items() if v[first])}"]
    for side, row in (("notebook", model[first]), ("C", c[first])):
        lines.append(f"  {side:8}  frame {row[FRAME]:.0f}  centre age {row[AGE]:.1f}  "
                     f"phase {row[PHASE]:.5f}  bpm {row[BPM]:.3f}")
    return False, "\n".join(lines)


def load_notebook():
    return Notebook(["Status", "streamShortEnergy", "enableFSM", "tempogramDebug",
                     "tempogramMeasurement", "streamTempogram"])


def run_sound(name, exe, novelty_exe):
    """Runs both sides on one sound, in a process of its own. Returns the same as compare."""
    nb = load_notebook()
    frame_sec = nb["H"] / nb["Fs"]
    if name == MADE_UP:
        novelty = make_song(frame_sec)
    else:
        novelty = read_novelty(novelty_exe, CLIP_FOLDER / name, nb["Fs"])
    model, states, resets = run_notebook(nb, novelty)
    return compare(name, model, run_c(exe, novelty, resets), states, resets, frame_sec)


def main():
    nb = load_notebook()
    exe = c_driver.build("tempogram", Path(__file__).with_name("driver.c"))
    novelty_exe = c_driver.build("novelty", Path(__file__).parents[1] / "novelty" / "driver.c")

    settings_match = compare_settings(nb, "tempogram", APP_SETTINGS, TEMPOGRAM_SETTINGS, C_ONLY)
    if nb["tempogram_mode"] != "mean":
        print(f"  tempogram_mode is {nb['tempogram_mode']!r}, but the C only has 'mean'")
        settings_match = False

    sounds = [MADE_UP]
    for clip in CLIPS:
        if (CLIP_FOLDER / clip).exists():
            sounds.append(clip)
        else:
            print(f"{clip}: skipped, not in {CLIP_FOLDER}")

    # At the same time, because the notebook side takes 10 to 20 s for each
    passed = 0
    with ProcessPoolExecutor(max_workers=4) as pool:
        for ok, text in pool.map(run_sound, sounds, [exe] * len(sounds), [novelty_exe] * len(sounds)):
            print(text)
            passed += ok
    print(f"{passed} of {len(sounds)} sounds match")
    return 0 if settings_match and passed == len(sounds) else 1


if __name__ == "__main__":
    sys.exit(main())
