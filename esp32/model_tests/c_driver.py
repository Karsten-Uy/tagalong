"""Builds a component with a small driver program, and runs it on this computer."""

import os
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

ESP32 = Path(__file__).resolve().parents[1]

# Settings that are different on the board. The C has to run at the notebook's rate, or the results
# could not be compared
OVERRIDES = {"AUDIO_SAMPLE_RATE_HZ": "44100"}


def build(component, driver):
    """Compiles driver with every .c file of src/components/<component>. Returns the program's path."""
    cc = os.environ.get("UT_CC", "gcc")
    if shutil.which(cc) is None:
        sys.exit(f"No C compiler ({cc}). See esp32/model_tests/README.md")
    folder = ESP32 / "src" / "components" / component
    exe = ESP32 / "build" / "model_tests" / f"{component}.exe"
    exe.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra",
                    f"-I{folder / 'include'}", f"-I{folder.parent / 'dsp_math' / 'include'}",
                    f"-I{ESP32 / 'src' / 'main'}", *(f"-D{k}={v}" for k, v in OVERRIDES.items()),
                    str(driver), *map(str, sorted(folder.glob("*.c"))), "-lm", "-o", str(exe)],
                   check=True)
    return exe


def run(exe, text):
    """Runs the program with text as its input. Returns its output as rows of numbers."""
    result = subprocess.run([str(exe)], input=text, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{exe.name} failed ({result.returncode}): {result.stderr}")
    return np.array([line.split() for line in result.stdout.splitlines()], dtype=float)
