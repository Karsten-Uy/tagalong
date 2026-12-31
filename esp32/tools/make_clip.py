"""Converts a 16-bit wav file to the format that src/main/audio_source.c plays from flash.

From esp32/:  python tools/make_clip.py recording.wav build/clip.bin

The result is a header of four 32-bit numbers (MAGIC, sample rate, number of samples, 0), then
the samples: mono, 16-bit. A recording at another sample rate is converted to RATE. Uses nothing
but Python itself.
"""

import array
import struct
import sys
import wave
from pathlib import Path

MAGIC = 0x50494C43  # "CLIP" in the file
RATE = 41667        # AUDIO_SAMPLE_RATE_HZ in app_config.h
MAX_BYTES = 6 * 1024 * 1024  # the clip partition in partitions.csv


def resample(samples, rate):
    """The samples at RATE, on straight lines between the old ones. Only dulls the highest treble."""
    out = array.array("h")
    for i in range((len(samples) - 1) * RATE // rate):
        at, rest = divmod(i * rate, RATE)
        out.append(samples[at] + (samples[at + 1] - samples[at]) * rest // RATE)
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    source, target = Path(sys.argv[1]), Path(sys.argv[2])
    if not source.exists():
        sys.exit(f"{source} does not exist")

    with wave.open(str(source)) as f:
        if f.getsampwidth() != 2:
            sys.exit(f"{source.name} must be 16-bit")
        rate = f.getframerate()
        channels = f.getnchannels()
        samples = array.array("h", f.readframes(f.getnframes()))

    if channels > 1:
        samples = array.array("h", (sum(samples[i:i + channels]) // channels
                                    for i in range(0, len(samples), channels)))

    if rate != RATE:
        samples = resample(samples, rate)

    room = (MAX_BYTES - 16) // 2
    if len(samples) > room:
        print(f"Only the first {room / RATE:.0f} s fit")
        samples = samples[:room]

    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(struct.pack("<4I", MAGIC, RATE, len(samples), 0) + samples.tobytes())
    peak = max(max(samples), -min(samples)) / 32768
    print(f"{source.name}: {len(samples) / RATE:.1f} s, peak {peak:.2f}, {target.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
