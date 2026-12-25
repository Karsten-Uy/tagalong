"""Compares the C novelty with the one in model/tempogram.ipynb, on every frame.

From esp32/:  make model_tests/novelty
"""

import sys
import wave
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import c_driver
from notebook import NOTEBOOK, Notebook
from settings import compare_settings

SECONDS = 5   # of each sound; the notebook side is slow
LIMIT = 1e-3  # the notebook uses double and the C uses float. Peaks are in the hundreds

CLIP_FOLDER = NOTEBOOK.parents[1] / "data" / "wav"
CLIPS = ["72_bpm_mixed_song.wav", "105_bpm_bass.wav", "121_bpm_rushing_ag.wav"]

# Each setting's name in C and in the notebook
APP_SETTINGS = {
    "AUDIO_SAMPLE_RATE_HZ": "Fs",
    "STFT_HOP_SAMPLES": "H",
}
NOVELTY_SETTINGS = {
    "STFT_WINDOW_SAMPLES": "N",
    "LOG_GAMMA": "gamma",
    "MEAN_FRAMES": "M",
}
C_ONLY = {"TWO_PI", "STFT_BINS"}


def make_plucks(rate):
    """Fading notes of different pitch and loudness, over quiet noise, after 1 s of silence."""
    rng = np.random.default_rng(0)
    t = np.arange(SECONDS * rate) / rate
    audio = 0.001 * rng.normal(size=len(t)) * (t > 1)
    for k, start in enumerate(np.arange(1.5, SECONDS, 0.3)):
        since = np.maximum(t - start, 0)
        note = sum(np.sin(2 * np.pi * 110 * 2 ** (k % 13 / 12) * h * since) / h for h in range(1, 8))
        audio += (t >= start) * 0.3 * 10 ** (-k % 3 / 2) * note * np.exp(-since / 0.2)
    return np.clip(audio, -1, 1).astype(np.float32)


def read_clip(path, rate):
    """The start of a 16-bit wav file, mixed to mono, from -1 to 1."""
    with wave.open(str(path)) as f:
        if f.getframerate() != rate or f.getsampwidth() != 2:
            sys.exit(f"{path.name} must be 16-bit, at {rate} Hz")
        data = np.frombuffer(f.readframes(SECONDS * rate), dtype="<i2").reshape(-1, f.getnchannels())
    return (data.mean(axis=1) / 32768).astype(np.float32)


def run_notebook(nb, audio):
    """The same steps as the notebook's runner cell, up to the novelty."""
    stft = nb.create("stream_stft", "streamSTFT")
    compress = nb.create("stream_log_compression", "streamLogCompression")
    derivative = nb.create("derivative_hwr", "streamDerivativeHWR")
    local_mean = nb.create("stream_trailing_local_mean", "streamTrailingLocalMean")
    batch = nb["STREAMING_BATCH_SIZE"]

    values = []
    for i in range(0, len(audio) - batch + 1, batch):
        frame = stft.process(audio[i:i + batch])
        if frame is not None:
            flux = derivative.process(compress.process(np.abs(frame)))
            values.append(max(0.0, flux - local_mean.process(flux)))
    return np.array(values)


def run_c(exe, audio):
    lines = [str(len(audio)), *(f"{x:.9g}" for x in audio)]
    return c_driver.run(exe, "\n".join(lines))[:, 0]


def compare(name, model, c, frame_sec):
    """Prints the result. Returns True if they match."""
    if len(model) != len(c):
        print(f"{name}: FAIL  {len(model)} frames in the notebook, {len(c)} in C")
        return False
    differs = ~(np.abs(c - model) <= LIMIT)
    if not differs.any():
        print(f"{name}: PASS  {len(model)} frames, peak {model.max():.0f}, "
              f"within {np.abs(c - model).max():.1e}")
        return True
    first = int(np.argmax(differs))
    print(f"{name}: FAIL  {int(differs.sum())} frames differ. The first is frame {first} "
          f"({first * frame_sec:.2f} s): notebook {model[first]:.5f}, C {c[first]:.5f}")
    return False


def main():
    nb = Notebook(["streamSTFT", "streamLogCompression", "streamDerivativeHWR", "streamTrailingLocalMean"])
    exe = c_driver.build("novelty", Path(__file__).with_name("driver.c"))
    settings_match = compare_settings(nb, "novelty", APP_SETTINGS, NOVELTY_SETTINGS, C_ONLY)

    sounds = {"made-up plucks": make_plucks(nb["Fs"])}
    for clip in CLIPS:
        if (CLIP_FOLDER / clip).exists():
            sounds[clip] = read_clip(CLIP_FOLDER / clip, nb["Fs"])
        else:
            print(f"{clip}: skipped, not in {CLIP_FOLDER}")

    passed = sum(compare(name, run_notebook(nb, audio), run_c(exe, audio), nb["H"] / nb["Fs"])
                 for name, audio in sounds.items())
    print(f"{passed} of {len(sounds)} sounds match")
    return 0 if settings_match and passed == len(sounds) else 1


if __name__ == "__main__":
    sys.exit(main())
