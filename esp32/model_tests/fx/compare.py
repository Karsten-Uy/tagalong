"""Compares the C delay and tremolo with the ones in model/fx.ipynb, on every sample.

From esp32/:  make model_tests/fx
"""

import math
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import c_driver
from notebook import NOTEBOOK, Notebook
from settings import compare_settings

FX_NOTEBOOK = NOTEBOOK.with_name("fx.ipynb")
BLOCK = 128
LIMIT = 1e-3  # the notebook uses double and the C uses float. The sound is -1 to 1

# In the order of fx_note_t
NOTES = ["whole", "half", "quarter", "dotted_eighth", "eighth", "eighth_triplet", "sixteenth"]

# Each setting's name in C, and its name in model_settings
APP_SETTINGS = {
    "AUDIO_SAMPLE_RATE_HZ": "Fs",
    "TEMPO_MIN_BPM": "TEMPO_MIN",
}
FX_SETTINGS = {
    "FX_NOTE_MAX_BEATS": "the longest note",
    "DELAY_MAX_STEP": "fxDelay.max_step",
    "DELAY_SMOOTH_SEC": "fxDelay.smooth, in seconds,",
    "DELAY_CROSSFADE_THRESHOLD_SEC": "DELAY_CROSSFADE_THRESHOLD",
    "DELAY_CROSSFADE_TIME_SEC": "DELAY_CROSSFADE_TIME",
    "DELAY_MAX_FEEDBACK": "the limit in fxDelay.set_feedback",
    "DELAY_DEFAULT_BPM": "fxDelay.bpm",
    "DELAY_DEFAULT_MIX": "fxDelay.target_mix",
    "DELAY_DEFAULT_FEEDBACK": "fxDelay.target_feedback",
    "TREMOLO_SMOOTH_SEC": "fxTremolo.smooth, in seconds,",
    "TREMOLO_WRAP_BEATS": "fxTremolo.BEAT_WRAP",
    "TREMOLO_DEFAULT_BPM": "fxTremolo.bpm",
    "TREMOLO_DEFAULT_DEPTH": "fxTremolo.depth",
}
C_ONLY = {"DELAY_DEFAULT_NOTE", "TREMOLO_DEFAULT_NOTE"}  # free to differ: every scenario sets its note


def model_settings(nb):
    """The notebook has some numbers inside its classes, so read them from new objects."""
    def seconds(smooth):
        return -1 / (nb["Fs"] * math.log(1 - smooth))

    delay, limited, tremolo = nb["fxDelay"](), nb["fxDelay"](), nb["fxTremolo"]()
    limited.set_feedback(100)
    values = [max(note.value for note in nb["noteSubdivision"]),
              delay.max_step, seconds(delay.smooth), nb["DELAY_CROSSFADE_THRESHOLD"],
              nb["DELAY_CROSSFADE_TIME"], limited.target_feedback,
              delay.bpm, delay.target_mix, delay.target_feedback,
              seconds(tremolo.smooth), tremolo.BEAT_WRAP, tremolo.bpm, tremolo.depth]
    return {"Fs": nb["Fs"], "TEMPO_MIN": nb["TEMPO_MIN"], **dict(zip(FX_SETTINGS.values(), values))}


def make_plucks(seconds, rate):
    """Fading notes of different pitch and loudness, over quiet noise."""
    rng = np.random.default_rng(0)
    t = np.arange(int(seconds * rate) // BLOCK * BLOCK) / rate
    audio = 0.001 * rng.normal(size=len(t))
    for k, start in enumerate(np.arange(0.01, seconds, 0.23)):
        since = np.maximum(t - start, 0)
        note = sum(np.sin(2 * np.pi * 110 * 2 ** (k % 13 / 12) * h * since) / h for h in range(1, 8))
        audio += (t >= start) * 0.4 * 10 ** (-k % 3 / 4) * note * np.exp(-since / 0.15)
    return np.clip(audio, -1, 1).astype(np.float32)


def note(name):
    return NOTES.index(name)


def delay_notes(rate):
    """Every note in turn, from an empty delay, for a little over two repeats each."""
    changes, t = [(0, "bpm", 137), (0, "feedback", 0.6)], 0
    for name, beats in zip(NOTES, [4, 2, 1, 0.75, 0.5, 1 / 3, 0.25]):
        changes += [(t, "note", note(name)), (t, "reset", 0)]
        t += 2.2 * beats * 60 / 137
    return t, changes


def tremolo_follows(rate):
    """What the tracker does: a new tempo and phase every other block, on a beat that speeds up."""
    rng = np.random.default_rng(1)
    changes, beat = [], 0.3
    for frame in range(int(6 * rate) // (2 * BLOCK)):
        t = frame * 2 * BLOCK / rate
        bpm = 95 + 5 * t
        phase = beat % 1 + rng.normal(scale=0.01)  # can be just below 0 or above 1
        lost = 3 < t < 3.5
        changes += [(t, "bpm", 0 if lost else bpm)] + ([] if lost else [(t, "phase", phase)])
        beat += bpm / 60 * 2 * BLOCK / rate
    return 6, changes


def scenarios(rate):
    """(effect, name, seconds, [(time in seconds, setting, value)])"""
    return [
        ("delay", "starting settings", 2.5, []),
        ("delay", "every note", *delay_notes(rate)),
        ("delay", "longest delay", 9, [(0, "bpm", 60), (0, "note", note("whole")), (0, "reset", 0)]),
        ("delay", "settings that change", 6, [
            (0, "bpm", 151.3), (0, "reset", 0), (0.5, "mix", 0.9), (1, "feedback", 0.9), (2, "mix", -1),
            (2.5, "mix", 7), (3, "enabled", 0), (3.7, "enabled", 1), (4, "feedback", -1), (5, "feedback", 0.3)]),
        # No feedback, or a difference during a glide would be repeated after it
        ("delay", "tempo changes", 5, [
            (0, "feedback", 0), (0, "reset", 0), (1, "bpm", 119), (2, "bpm", 0), (2.2, "bpm", 121.5),
            (4, "bpm", 121)]),
        # With feedback, so an error in a fade is repeated. Only changes large enough to fade:
        # some alone, one during a fade, on and off around fades, and a reset during one
        ("delay", "crossfades", 7, [
            (0, "feedback", 0.7), (0, "reset", 0), (1, "bpm", 96), (2, "note", note("eighth")),
            (3, "bpm", 140), (3.05, "bpm", 90), (4, "note", note("quarter")), (4.03, "enabled", 0),
            (4.5, "bpm", 131), (4.55, "enabled", 1), (5.5, "bpm", 100), (5.55, "reset", 0)]),
        ("tremolo", "starting settings", 2.5, []),
        ("tremolo", "every note", 14, [(0, "bpm", 137)] + [(2 * k, "note", k) for k in range(len(NOTES))]),
        ("tremolo", "settings that change", 5, [
            (0.2, "depth", 1), (1.1, "enabled", 0), (1.6, "enabled", 1), (2, "depth", 9), (2.6, "bpm", 200),
            (3.3, "phase", 0.5), (3.6, "depth", -1), (4, "depth", 0.7), (4.5, "reset", 0)]),
        ("tremolo", "following a tracker", *tremolo_follows(rate)),
    ]


def by_block(changes, rate):
    """{block: [(setting, value)]}: a change is made before the first block that starts at its time."""
    blocks = {}
    for t, setting, value in changes:
        blocks.setdefault(math.ceil(t * rate / BLOCK - 1e-6), []).append((setting, value))
    return blocks


def run_notebook(nb, effect, audio, changes):
    """Returns the output, and which samples to compare."""
    fx = nb["fxDelay" if effect == "delay" else "fxTremolo"]()
    out = np.zeros(len(audio))
    check = np.ones(len(audio), dtype=bool)
    for i in range(0, len(audio), BLOCK):
        for setting, value in changes.get(i // BLOCK, []):
            if setting == "reset":
                fx.reset()
                check[i:] = True  # any glide is over
            elif setting == "note":
                fx.set_note(nb["noteSubdivision"][NOTES[int(value)]])
            else:
                getattr(fx, f"set_{setting}")(bool(value) if setting == "enabled" else value)
        if effect == "delay" and i // BLOCK in changes:
            # The C glides at a slightly different speed: a float this large cannot hold
            # steps of exactly 0.01. So leave out each glide, and 40% extra. A glide waits
            # for a crossfade to end. Crossfades are compared
            fading = fx.cross_gain > 0
            change = abs(fx.target_delay_samples - (fx.next_delay_samples if fading else fx.delay_samples))
            if change < fx.cross_threshold:
                wait = (1 - fx.cross_gain) / fx.cross_step if fading else 0
                check[i:i + math.ceil(wait + 1.4 * change / fx.max_step)] = False
        fx.process(audio[i:i + BLOCK], out[i:i + BLOCK])
    return out, check


def run_c(exe, effect, audio, changes):
    lines = [f"{effect} {len(audio) // BLOCK}"]
    for b in range(len(audio) // BLOCK):
        now = changes.get(b, [])
        lines.append(" ".join([str(len(now)), *(f"{setting} {value:.9g}" for setting, value in now)]))
        lines.append(" ".join(f"{x:.9g}" for x in audio[b * BLOCK:(b + 1) * BLOCK]))
    return c_driver.run(exe, "\n".join(lines))[:, 0]


def compare(name, model, c, check, rate):
    """Prints the result. Returns True if they match."""
    if check.mean() < 0.3:
        print(f"{name}: FAIL  only {check.sum() / rate:.1f} s left to compare. Change its scenario")
        return False
    if len(model) != len(c):
        print(f"{name}: FAIL  {len(model)} samples in the notebook, {len(c)} in C")
        return False
    difference = np.where(check, np.abs(c - model), 0)
    differs = ~(difference <= LIMIT)
    if not differs.any():
        print(f"{name}: PASS  {check.sum() / rate:.1f} of {len(model) / rate:.1f} s compared, "
              f"within {difference.max():.1e}")
        return True
    first = int(np.argmax(differs))
    print(f"{name}: FAIL  {int(differs.sum())} samples differ. The first is sample {first} "
          f"({first / rate:.3f} s): notebook {model[first]:.5f}, C {c[first]:.5f}")
    return False


def load():
    return Notebook(["noteSubdivision", "fxDelay", "fxTremolo"], FX_NOTEBOOK)


def run_scenario(k, exe):
    """Runs one scenario both ways, in a process of its own: the notebook side is slow."""
    nb = load()
    effect, _, seconds, timed = scenarios(nb["Fs"])[k]
    timed = [(0, "note", note("quarter")), (0, "reset", 0)] + timed
    audio, changes = make_plucks(seconds, nb["Fs"]), by_block(timed, nb["Fs"])
    return *run_notebook(nb, effect, audio, changes), run_c(exe, effect, audio, changes)


def main():
    nb = load()
    exe = c_driver.build("fx", Path(__file__).with_name("driver.c"))
    settings_match = compare_settings(model_settings(nb), "fx", APP_SETTINGS, FX_SETTINGS, C_ONLY)

    tests, passed = scenarios(nb["Fs"]), 0
    with ProcessPoolExecutor(max_workers=4) as pool:
        results = pool.map(run_scenario, range(len(tests)), [exe] * len(tests))
        for (effect, name, *_), (model, check, c) in zip(tests, results):
            passed += compare(f"{effect}, {name}", model, c, check, nb["Fs"])
    print(f"{passed} of {len(tests)} match")
    return 0 if settings_match and passed == len(tests) else 1


if __name__ == "__main__":
    sys.exit(main())
