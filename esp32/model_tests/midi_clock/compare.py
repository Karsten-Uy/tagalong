"""Compares the C MIDI clock with midiClock in model/tempogram.ipynb, on every tick.

From esp32/:  make model_tests/midi_clock
"""

import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import c_driver
from notebook import Notebook

SONGS = 4
SECONDS = 120
TIME_LIMIT = 1e-5  # s; the notebook uses double and the C uses float

START, STOP, COUNT, DELAY = 0, 1, 2, 3  # columns of the C output; the delays fill the rest


def make_beats(nb, seed):
    """A made-up song, played by the notebook's NCO. Per frame: active, beat, phase, bpm, and
    the new phase if it jumped, or None."""
    rng = np.random.default_rng(seed)
    frame_sec = nb["H"] / nb["Fs"]
    nco = nb["trackerNco"](frame_sec, nb["tempo_min"], nb["tempo_max"])
    update = nb["tempogram_update"]

    rows, step, left = [], 0.0, 0
    for k in range(int(SECONDS / frame_sec)):
        t = k * frame_sec
        playing = 2 < t < 50 or 58 < t < 115
        if playing and not nco.is_running():
            nco.lock(rng.random(), rng.uniform(70, 200))
        elif not playing and nco.is_running():
            nco.reset()

        # Corrections spread over the frames, like in the tracker
        if left > 0:
            nco.adjust_phase(step)
            left -= 1
        beat = nco.tick(t) is not None
        # Rounded to float here, so that both sides get exactly the same numbers
        row = [nco.is_running(), beat, float(np.float32(nco.get_phase())), float(np.float32(nco.get_bpm())), None]

        if nco.is_running() and k % update == 0:
            if rng.random() < 0.08:  # a re-lock: another phase and tempo
                nco.lock(rng.random(), rng.uniform(70, 200))
                row[4] = float(np.float32(nco.get_phase()))
                left = 0
            else:
                step, left = rng.uniform(-0.025, 0.025) / update, update
                nco.adjust_bpm(rng.uniform(-0.3, 0.3))
        rows.append(row)
    return rows


def run_notebook(nb, beats):
    """The same steps as trackerPll.tick. Returns the ticks' times, and the frames with a Start and a Stop."""
    frame_sec = nb["H"] / nb["Fs"]
    clock = nb["midiClock"](frame_sec)
    ticks, starts, stops = [], [], []
    for k, (active, beat, phase, bpm, jumped_to) in enumerate(beats):
        if active and not clock.running:
            clock.start()
            starts.append(k)
        elif not active and clock.running:
            clock.stop()
            stops.append(k)
        ticks.extend(clock.tick(phase, bpm, beat, k * frame_sec))
        if jumped_to is not None:
            clock.relock(jumped_to)
    return np.array(ticks), starts, stops


def run_c(exe, nb, beats):
    frame_sec = nb["H"] / nb["Fs"]
    lines = [str(len(beats))]
    for active, beat, phase, bpm, jumped_to in beats:
        lines.append(f"{int(jumped_to is not None)} {int(active)} {int(beat)} {phase:.9g} {bpm:.9g}")
        if jumped_to is not None:
            lines.append(f"{jumped_to:.9g}")
    rows = c_driver.run(exe, "\n".join(lines))

    # The C sends every tick one frame after its real time, so take that off again
    ticks = [(k - 1) * frame_sec + row[DELAY + i] for k, row in enumerate(rows) for i in range(int(row[COUNT]))]
    return np.array(ticks), list(np.flatnonzero(rows[:, START])), list(np.flatnonzero(rows[:, STOP]))


def compare(name, model, c, jumps):
    """Prints the result. Returns True if they match."""
    for label, m, k in (("Starts", model[1], c[1]), ("Stops", model[2], c[2])):
        if m != k:
            print(f"{name}: FAIL  {label} at frames {m} in the notebook, {k} in C")
            return False
    if len(model[0]) != len(c[0]):
        print(f"{name}: FAIL  {len(model[0])} ticks in the notebook, {len(c[0])} in C")
        return False
    off = np.abs(model[0] - c[0])
    if not (off <= TIME_LIMIT).all():
        first = int(np.argmax(~(off <= TIME_LIMIT)))
        print(f"{name}: FAIL  the first tick that differs is number {first}: "
              f"{model[0][first]:.6f} s in the notebook, {c[0][first]:.6f} s in C")
        return False
    print(f"{name}: PASS  {len(off)} ticks, {jumps} re-locks, {len(model[1])} Starts, {len(model[2])} Stops, "
          f"times within {off.max() * 1e6:.2f} us")
    return True


def main():
    nb = Notebook(["trackerNco", "midiClock"])
    exe = c_driver.build("midi_clock", Path(__file__).with_name("driver.c"))
    passed = 0
    for seed in range(SONGS):
        beats = make_beats(nb, seed)
        jumps = sum(row[4] is not None for row in beats)
        passed += compare(f"song {seed}", run_notebook(nb, beats), run_c(exe, nb, beats), jumps)
    print(f"{passed} of {SONGS} songs match")
    return 0 if passed == SONGS else 1


if __name__ == "__main__":
    sys.exit(main())
