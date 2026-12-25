"""Compares the C tracker with trackerPll in model/tempogram.ipynb, on every frame.

From esp32/:  make model_tests/tracker
"""

import math
import sys
from pathlib import Path
from types import SimpleNamespace

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import c_driver
from notebook import Notebook
from settings import compare_settings

SONGS = 4
PHASE_LIMIT = 1e-3  # cycles; the notebook uses double and the C uses float
BPM_LIMIT = 1e-2

STATES = ["SILENT", "WARMUP", "PLAYING", "COOLDOWN"]  # in the order of tracker_fsm_state_t
STATE, ACTIVE, BEAT, PHASE, BPM, LOCKED = range(6)    # columns of both outputs

# Each setting's name in C and in the notebook. Compared directly, because a song only
# shows a wrong limit if something in it lands close to that limit.
APP_SETTINGS = {
    "AUDIO_SAMPLE_RATE_HZ": "Fs",
    "STFT_HOP_SAMPLES": "H",
    "TEMPOGRAM_UPDATE_FRAMES": "tempogram_update",
    "TEMPO_MIN_BPM": "tempo_min",
    "TEMPO_MAX_BPM": "tempo_max",
    "TRACKER_ON_LEVEL": "enable_on_level",
}
TRACKER_SETTINGS = {
    "LF_ALPHA": "tracker_alpha",
    "LF_BETA": "tracker_beta",
    "PD_TAU_SEC": "tracker_iq_tau",
    "PD_CONFIDENCE_MIN": "tracker_iq_conf_min",
    "LOCK_COUNT": "tracker_lock_n",
    "LOCK_TOL": "tracker_lock_tol",
    "GATE_PHASE_CYCLES": "tracker_gate_phase_cycles",
    "GATE_TEMPO_FRAC": "tracker_gate_tempo_frac",
    "GATE_RATIO_TOL": "tracker_gate_ratio_tol",
    "RELOCK_SEC": "tracker_relock_sec",
    "RELOCK_TOL": "tracker_relock_tol",
    "ENERGY_WINDOW_SEC": "enable_energy_win_sec",
    "FSM_OFF_FRAC": "enable_off_frac",
    "FSM_LEVEL_TAU_SEC": "enable_level_tau_down",
    "FSM_WARMUP_SEC": "enable_warmup_sec",
    "FSM_COOLDOWN_SEC": "enable_cooldown_sec",
}
C_ONLY = {"RELOCK_MAX_COUNT", "GATE_RATIOS"}  # an array size, and a list the notebook has in its code


def make_song(seed, frame_sec, window, update_frames):
    """130 s of made-up music: per frame its novelty, and its tempogram measurement or None."""
    rng = np.random.default_rng(seed)
    n = int(130 / frame_sec)
    t = np.arange(n) * frame_sec

    # Drifts around 100 bpm, jumps to 131 at 35 s, stops at 60 s, and comes back at 88
    bpm = np.where(t < 35, 100 + 4 * np.sin(t / 12), np.where(t < 65, 131, 88))
    playing = ((t > 3) & (t < 60)) | ((t > 72) & (t < 110))
    phase = np.cumsum(bpm / 60 * frame_sec)
    from_beat = (phase + 0.5) % 1 - 0.5
    novelty = playing * 6 * np.exp(-(from_beat / 0.02) ** 2) * rng.uniform(0.6, 1.2, n)
    novelty = (novelty + 0.02 * rng.random(n)).astype(np.float32)

    measurements = [None] * n
    for newest in range(math.ceil(window / update_frames) * update_frames, n, update_frames):
        centre = newest - (window - 1) / 2
        true_bpm = bpm[int(centre)]
        meas_bpm = true_bpm * (1 + rng.normal(0, 0.004))
        meas_phase = (np.interp(centre, np.arange(n), phase) + rng.normal(0, 0.01)) % 1

        # From 18 s: 9 wrong tempos, a right one, then 9 more. Not enough in a row to re-lock
        burst = newest // update_frames - math.ceil(18 / frame_sec / update_frames)
        if 0 <= burst < 19:
            if burst != 9:
                meas_bpm = 130.0
        else:  # otherwise a few wrong ones: double, half or anything
            kind = rng.random()
            if kind < 0.06:
                meas_bpm *= 2
            elif kind < 0.10:
                meas_bpm *= 0.5
            elif kind < 0.16:
                meas_bpm = rng.uniform(60, 220)
        # Rounded to float here, so that both sides get exactly the same numbers
        measurements[newest] = float(np.float32(meas_bpm)), float(np.float32(meas_phase))
    return novelty, measurements


def run_notebook(nb, novelty, measurements):
    """The same steps as the notebook's runner cell, from the novelty on."""
    fsm = nb.create("enable_fsm", "enableFSM")
    energy = nb.create("gate_energy", "streamShortEnergy")
    tracker = nb.create("tracker", "trackerPll")
    frame_sec = nb["H"] / nb["Fs"]

    rows = []
    for k, value in enumerate(novelty):
        now_energy = energy.process(float(value))
        if k % nb["tempogram_update"] == 0:
            fsm.process_event(now_energy)
        state = fsm.get_state()
        beats, locks = len(tracker.beat_log), len(tracker.lock_log)

        tracker.tick(k * frame_sec, state, float(value))
        if measurements[k] is not None:
            bpm, phase = measurements[k]
            meas = SimpleNamespace(newest_frame=k, centre_frame=k - (nb["W"] - 1) / 2,
                                   phase_centre_rad=phase * 2 * math.pi, bpm=bpm)
            tracker.update(meas, state, k * frame_sec)

        rows.append((STATES.index(state.name), tracker.nco.is_running(),
                     len(tracker.beat_log) > beats, tracker.nco.get_phase(),
                     tracker.nco.get_bpm(), len(tracker.lock_log) > locks))
    return np.array(rows, dtype=float)


def run_c(exe, nb, novelty, measurements):
    lines = [f"{len(novelty)} {(nb['W'] - 1) / 2}"]
    for value, meas in zip(novelty, measurements):
        lines.append(f"{value:.9g} " + ("0 0 0" if meas is None else f"1 {meas[0]:.9g} {meas[1]:.9g}"))
    return c_driver.run(exe, "\n".join(lines))


def compare(name, model, c, frame_sec):
    """Prints the result. Returns True if they match."""
    if len(model) != len(c):
        print(f"{name}: FAIL  {len(model)} frames in the notebook, {len(c)} in C")
        return False

    # The C stops the beat as soon as the state is SILENT; the notebook only at the
    # next measurement. That is on purpose, so SILENT frames only compare the state.
    awake = model[:, STATE] != STATES.index("SILENT")
    phase_off = np.abs((c[:, PHASE] - model[:, PHASE] + 0.5) % 1 - 0.5) * awake
    bpm_off = np.abs(c[:, BPM] - model[:, BPM]) * awake
    wrong = {"state": c[:, STATE] != model[:, STATE]}
    for label, column in (("active", ACTIVE), ("beat", BEAT), ("lock", LOCKED)):
        wrong[label] = (c[:, column] != model[:, column]) & awake
    wrong["phase"] = ~(phase_off <= PHASE_LIMIT)
    wrong["bpm"] = ~(bpm_off <= BPM_LIMIT)

    differs = np.any(list(wrong.values()), axis=0)
    if not differs.any():
        print(f"{name}: PASS  {int(model[:, BEAT].sum())} beats, {int(model[:, LOCKED].sum())} locks, "
              f"phase within {phase_off.max():.1e} cycles, tempo within {bpm_off.max():.1e} bpm")
        return True

    first = int(np.argmax(differs))
    print(f"{name}: FAIL  {int(differs.sum())} frames differ. The first is frame {first} "
          f"({first * frame_sec:.2f} s), in: {', '.join(k for k, v in wrong.items() if v[first])}")
    for side, row in (("notebook", model[first]), ("C", c[first])):
        print(f"  {side:8}  {STATES[int(row[STATE])]:8}  active {row[ACTIVE]:.0f}  beat {row[BEAT]:.0f}  "
              f"phase {row[PHASE]:.5f}  bpm {row[BPM]:.3f}  lock {row[LOCKED]:.0f}")
    return False


def main():
    nb = Notebook(["Status", "streamShortEnergy", "enableFSM", "trackerNco", "midiClock",
                   "gateDecision", "phaseDetectorIQ", "trackerPll"])
    exe = c_driver.build("tracker", Path(__file__).with_name("driver.c"))
    frame_sec = nb["H"] / nb["Fs"]

    settings_match = compare_settings(nb, "tracker", APP_SETTINGS, TRACKER_SETTINGS, C_ONLY)
    passed = 0
    for seed in range(SONGS):
        novelty, measurements = make_song(seed, frame_sec, nb["W"], nb["tempogram_update"])
        model = run_notebook(nb, novelty, measurements)
        c = run_c(exe, nb, novelty, measurements)
        passed += compare(f"song {seed}", model, c, frame_sec)
    print(f"{passed} of {SONGS} songs match")
    return 0 if settings_match and passed == SONGS else 1


if __name__ == "__main__":
    sys.exit(main())
