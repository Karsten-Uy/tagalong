"""The pedal as a window, to try the controls before building it. From esp32/:  make pedal_sim"""

import ctypes
import math
import os
import shutil
import subprocess
import sys
import time
import tkinter as tk
from pathlib import Path
from tkinter import ttk

import numpy as np

import controls as logic

try:
    import sounddevice as sd
    import soundfile as sf
except ImportError:
    sys.exit("Needs two more libraries:  pip install sounddevice soundfile")

ESP32 = Path(__file__).resolve().parents[1]
RECORDINGS = ESP32.parent / "data" / "wav"
RATE = 41667  # AUDIO_SAMPLE_RATE_HZ in app_config.h
BLOCK = 512  # samples per call; a multiple of AUDIO_BLOCK_SAMPLES
LIVE = "Live input"


# ---- Audio engine -----------------------------------------------------------

class Controls(ctypes.Structure):  # controls_t in engine.c
    _fields_ = [(n, ctypes.c_float) for n in ("input_gain", "mix", "feedback", "depth", "click_level",
                                            "output_gain")] + \
               [(n, ctypes.c_int32) for n in ("delay_note", "tremolo_note", "tremolo_first", "delay_on", "tremolo_on", "click_on", "held",
                                            "output_mixed")] + \
               [(n, ctypes.c_float) for n in ("held_bpm", "start_bpm", "tap_phase")] + \
               [("tap_count", ctypes.c_int32), ("hint_bpm", ctypes.c_float), ("reset_count", ctypes.c_int32)]


class Status(ctypes.Structure):  # status_t in engine.c
    _fields_ = [("state", ctypes.c_int32), ("active", ctypes.c_int32), ("tracked_bpm", ctypes.c_float),
                ("bpm", ctypes.c_float), ("phase", ctypes.c_float),
                ("peak", ctypes.c_float)]


def build():
    """Compiles engine.c and the firmware's components, if any of them changed."""
    components = ESP32 / "src" / "components"
    names = ("dsp_math", "novelty", "tempogram", "tracker", "beat_clock", "fx", "output")
    sources = [Path(__file__).with_name("engine.c")] + \
              [c for n in names for c in sorted((components / n).glob("*.c"))]
    headers = [h for n in names for h in (components / n).rglob("*.h")] + \
              [ESP32 / "src" / "main" / "app_config.h"]
    # Windows locks the file while a simulator is open, so each version gets its own name
    newest = max(f.stat().st_mtime_ns for f in sources + headers)
    dll = ESP32 / "build" / "pedal_sim" / f"engine_{newest}.dll"
    if dll.exists():
        return dll
    cc = os.environ.get("UT_CC", "gcc")
    if shutil.which(cc) is None:
        sys.exit(f"No C compiler ({cc}). See esp32/model_tests/README.md")
    dll.parent.mkdir(parents=True, exist_ok=True)
    result = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-shared", "-static",
                             f"-I{ESP32 / 'src' / 'main'}",
                             *(f"-I{components / n / 'include'}" for n in names),
                             *map(str, sources), "-lm", "-o", str(dll)])
    if result.returncode != 0:
        sys.exit("The engine did not compile")
    for old in dll.parent.glob("engine*.dll"):
        if old != dll:
            try:
                old.unlink()
            except OSError:
                pass  # still open in another window
    return dll


class Engine:
    def __init__(self):
        self.lib = ctypes.CDLL(str(build()))
        self.lib.engine_create.restype = ctypes.c_void_p
        self.lib.engine_process.argtypes = [ctypes.c_void_p, ctypes.POINTER(Controls), ctypes.c_void_p,
                                            ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(Status)]
        self.lib.engine_destroy.argtypes = [ctypes.c_void_p]
        self.lib.engine_destroy.restype = None
        self.handle = None
        self.power_cycle()

    def power_cycle(self):
        """Starts again. The audio must be stopped, because this frees the old one."""
        handle = self.lib.engine_create()
        if not handle:
            sys.exit("The engine refused the settings in app_config.h")
        self.lib.engine_destroy(self.handle)
        self.status = Status()
        self.handle = handle

    def process(self, controls, samples):
        out = np.empty((len(samples), 2), np.float32)
        snapshot = Controls.from_buffer_copy(controls)
        self.lib.engine_process(self.handle, ctypes.byref(snapshot), samples.ctypes.data,
                                out.ctypes.data, len(samples), ctypes.byref(self.status))
        return out


class Player:
    """Feeds a recording or the live input through the engine, to the speakers."""

    def __init__(self, engine, controls):
        self.engine, self.controls = engine, controls
        self.stream = None
        self.clip, self.position = None, 0
        self.peak = 0.0
        self.late = 0

    def _run(self, samples, out, status):
        self.late += bool(status)
        out[:] = self.engine.process(self.controls, samples)
        self.peak = max(self.peak, self.engine.status.peak)

    def _clip_callback(self, out, frames, _time, status):
        where = np.arange(self.position, self.position + frames) % len(self.clip)
        self.position = (self.position + frames) % len(self.clip)
        self._run(self.clip[where], out, status)

    def _live_callback(self, samples, out, _frames, _time, status):
        self._run(np.ascontiguousarray(samples[:, 0]), out, status)

    def start(self, source):
        self.stop()
        settings = dict(samplerate=RATE, blocksize=BLOCK, dtype="float32")
        if source == LIVE:
            # WASAPI has much less delay than the default, which matters when you hear yourself
            wasapi = next((a for a in sd.query_hostapis() if "WASAPI" in a["name"]), None)
            if wasapi and min(wasapi["default_input_device"], wasapi["default_output_device"]) >= 0:
                settings.update(device=(wasapi["default_input_device"], wasapi["default_output_device"]),
                                extra_settings=sd.WasapiSettings(auto_convert=True), latency="low")
            self.stream = sd.Stream(channels=(1, 2), callback=self._live_callback, **settings)
        else:
            samples, rate = sf.read(RECORDINGS / source, dtype="float32", always_2d=True)
            clip = samples.mean(axis=1)
            if rate != RATE:
                clip = np.interp(np.arange(0, len(clip) - 1, rate / RATE), np.arange(len(clip)), clip)
            self.clip, self.position = clip.astype(np.float32), 0
            self.stream = sd.OutputStream(channels=2, callback=self._clip_callback, **settings)
        self.stream.start()

    def stop(self):
        if self.stream:
            self.stream.close()
            self.stream = None

    def latency(self):
        """Seconds from the engine to your ears."""
        if not self.stream:
            return 0.0
        latency = self.stream.latency
        return latency[1] if isinstance(latency, tuple) else latency


# ---- Window -----------------------------------------------------------------

NAME = "KIRBEAT TRACKER"
BOX = (95, 175)  # mm. All positions below are in mm too, from the top left corner
# Left, top, right, bottom and colour: the delay, the tremolo and the tempo
ZONES = ((0, 0, 47.5, 98.5, "#1c4a94"), (47.5, 0, 95, 98.5, "#96282b"), (0, 98.5, 95, 175, "#1f4236"))
NOTE_ZONE = (47.5, 46, 14.5, "#63308c")  # centre, radius, and blue and red mixed: Note sets both effects
KNOBS = {"MIX": (12, 18), "FEEDBACK": (36, 18), "DEPTH": (75, 18), "NOTE": (47.5, 46)}
SWITCHES = {"DELAY": (20, 78), "TREMOLO": (75, 78), "TAP": (20, 155), "CLICK": (75, 155)}

# The right side, folded out next to the top. x is how far down from the lid
SIDE_DEPTH = 50
JACK_IN = (38, 35)
BUTTONS = {"LEVEL": (15, 75), "VOL -": (15, 95), "VOL +": (15, 107), "BPM -": (15, 127), "BPM +": (15, 139)}
STEPS = {"VOL -": -1, "VOL +": 1, "BPM -": -1, "BPM +": 1}

KEYS = {"d": "DELAY", "t": "TREMOLO", "space": "TAP", "c": "CLICK", "l": "LEVEL", "left": "VOL -", "right": "VOL +",
        "down": "BPM -", "up": "BPM +"}
LIGHTS = {"DELAY": (20, 63, "#3aa0ff"), "TREMOLO": (75, 63, "#ff4a3d"), "CLICK": (75, 140, "#35e06a"),
          "BEAT": (47.5, 140, "#ffd23a"), "HOLD": (20, 140, "#35e06a"),
          "SLOWER": (12, 119, "#ffffff"), "FASTER": (83, 119, "#ffffff")}
CASE, LIGHT_OFF, TEXT = "#2b2f36", "#14161a", "#d8dbe0"
SEGMENTS = {**dict(zip("0123456789", ("abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc",
                                      "abcdefg", "abcfgd"))),
            "-": "g", "C": "afed", "G": "afedc", "L": "fed", "I": "ef", "P": "abfge", " ": "", "O": "abcdef", "n": "ceg",
            "F": "afge", "d": "bcdeg", "S": "afgcd", "E": "afged", "b": "fgedc", "o": "gedc", "t": "fged", "h": "fgec"}
SEGMENT_LINES = {"a": (0, 0, 1, 0), "b": (1, 0, 1, 1), "c": (1, 1, 1, 2), "d": (0, 2, 1, 2),
                 "e": (0, 1, 0, 2), "f": (0, 0, 0, 1), "g": (0, 1, 1, 1)}


def blend(low, high, amount):
    pair = zip(bytes.fromhex(low[1:]), bytes.fromhex(high[1:]))
    return "#" + "".join(f"{round(a + (b - a) * amount):02x}" for a, b in pair)


class Window:
    def __init__(self, root):
        self.root = root
        root.title("Pedal simulator")
        root.resizable(False, False)
        self.scale = min(4.2, (root.winfo_screenheight() - 140) / BOX[1])

        self.controls = Controls(input_gain=1.0, start_bpm=logic.BPM_START)
        self.engine = Engine()
        self.player = Player(self.engine, self.controls)
        self.turns = {"MIX": 0.5, "FEEDBACK": 0.5, "DEPTH": 0.5, "NOTE": 0.625}
        self.tempo = logic.Tempo()
        self.click_switch = logic.HoldSwitch()
        self.settled = logic.SettledTempo()
        self.drift_lights = logic.DriftLights()
        self.notes = logic.Notes()
        self.effect_switches = {"DELAY": logic.HoldSwitch(), "TREMOLO": logic.HoldSwitch()}
        self.down = set()   # switches and buttons being pressed
        self.click_on, self.volume = False, logic.VOLUME_START
        self.level_button = logic.HoldSwitch()
        self.output_mixed, self.output_db = False, 0
        self.volume_sets_output = False  # VOL - and + change the output gain, not the click
        self.repeats = {name: logic.RepeatButton() for name in STEPS}
        self.message, self.message_until = "", 0.0
        self.drag = None
        self.mouse_down = None  # what the mouse is pressing. Keys can be down at the same time
        self.shown, self.shown_at, self.clip_until = "---", 0.0, 0.0

        self.draw_pedal()
        self.draw_side()
        self.draw_bench()
        root.bind("<KeyPress>", self.key_press)
        root.bind("<KeyRelease>", self.key_release)
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.refresh()

    # -- Pedal --

    def draw_pedal(self):
        s = self.scale
        self.canvas = tk.Canvas(self.root, width=BOX[0] * s, height=BOX[1] * s, bg=CASE,
                                highlightthickness=0)
        self.canvas.grid(row=0, column=0)
        self.lights, self.pointers, self.pads = {}, {}, {}
        for left, top, right, bottom, colour in ZONES:
            self.canvas.create_rectangle(left * s, top * s, right * s, bottom * s, fill=colour, outline=CASE, width=3)
        x, y, r, colour = NOTE_ZONE
        self.circle(x, y, r, fill=colour, outline=CASE, width=3)

        for name, (x, y) in KNOBS.items():
            tag = f"knob_{name}"
            self.circle(x, y, 7.5, fill="#0d0e10", outline="#666b75", width=2, tags=tag)
            self.pointers[name] = self.canvas.create_line(0, 0, 0, 0, fill="white", width=3, tags=tag)
            self.label(x, y + 10.3, name)
            self.canvas.tag_bind(tag, "<Button-1>", lambda e, n=name: self.start_drag(n, e))
            self.canvas.tag_bind(tag, "<Double-Button-1>", lambda e, n=name: self.turn(n, 0.5))
        for i, (text, _) in enumerate(logic.NOTES):
            angle = math.radians(-135 + 270 * (i + 0.5) / 4)
            self.label(KNOBS["NOTE"][0] + 11 * math.sin(angle), KNOBS["NOTE"][1] - 10.5 * math.cos(angle), text)

        for name, (x, y) in SWITCHES.items():
            tag = f"switch_{name}"
            self.circle(x, y, 9, fill="#3a3f48", outline="", tags=tag)  # easier to hit with a mouse
            self.pads[name] = self.circle(x, y, 6.25, fill="#b9bec7", outline="#7b808a", width=2, tags=tag)
            self.label(x, y + 12, "TAP / HOLD" if name == "TAP" else name)
            self.canvas.tag_bind(tag, "<Button-1>", lambda e, n=name: self.mouse_press(n))
        self.canvas.bind("<B1-Motion>", self.move_drag)
        self.canvas.bind("<ButtonRelease-1>", self.mouse_release)
        self.canvas.bind("<MouseWheel>", self.wheel)

        for name, (x, y, _) in LIGHTS.items():
            self.lights[name] = self.circle(x, y, 2.5, fill=LIGHT_OFF, outline="#555")
        for name, text in (("SLOWER", "slower"), ("FASTER", "faster"), ("BEAT", "beat")):
            self.label(LIGHTS[name][0], LIGHTS[name][1] + 5, text)

        # The name, on a plate where the three zones meet
        self.canvas.create_rectangle(22.5 * s, 93 * s, 72.5 * s, 104 * s, fill=LIGHT_OFF, outline="#f3e6c0", width=2)
        self.canvas.create_text(47.5 * s, 98.5 * s, text=NAME, fill="#f3e6c0", font=("Georgia", -round(4.2 * s), "bold"))

        # 4 digits, in a module about 42 mm wide
        self.canvas.create_rectangle(26.5 * s, 113 * s, 68.5 * s, 126 * s, fill="#100607", outline="#555")
        self.digits = []
        for i in range(4):
            x, y = 30.5 + i * 9.3, 115
            self.digits.append({seg: self.canvas.create_line(
                (x + 5.2 * x0) * s, (y + 4.5 * y0) * s, (x + 5.2 * x1) * s, (y + 4.5 * y1) * s,
                width=1.1 * s, capstyle=tk.ROUND) for seg, (x0, y0, x1, y1) in SEGMENT_LINES.items()})

    def draw_side(self):
        s = self.scale
        self.side = tk.Canvas(self.root, width=SIDE_DEPTH * s, height=BOX[1] * s, bg="#23262c", highlightthickness=0)
        self.side.grid(row=0, column=1, padx=(4, 0))
        text = dict(fill=TEXT, font=("Segoe UI", -round(3.2 * s)))
        self.side.create_text(SIDE_DEPTH / 2 * s, 7 * s, text="right side", **text)
        self.side.create_text(3 * s, 168 * s, text="◄ lid", anchor="w", **text)
        self.side.create_text((SIDE_DEPTH - 3) * s, 168 * s, text="base ►", anchor="e", **text)

        x, y = JACK_IN
        for r, colour in ((7, "#8d929b"), (3.2, "#08090a")):
            self.side.create_oval((x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s, fill=colour, outline="")
        self.side.create_text(x * s, (y + 10) * s, text="IN", **text)

        for name, (x, y) in BUTTONS.items():
            tag = "button_" + name.replace(" ", "")
            self.side.create_rectangle((x - 3) * s, (y - 3) * s, (x + 3) * s, (y + 3) * s, fill="#9a9fa8",
                                       outline="#555", tags=tag)
            self.pads[name] = self.side.create_oval((x - 1.75) * s, (y - 1.75) * s, (x + 1.75) * s, (y + 1.75) * s,
                                                    fill="#17181b", outline="", tags=tag)
            self.side.create_text((x + 6) * s, y * s, text=name.replace("-", "−"), anchor="w", **text)
            self.side.tag_bind(tag, "<Button-1>", lambda e, n=name: self.mouse_press(n))
        self.side.bind("<ButtonRelease-1>", self.mouse_release)

    def circle(self, x, y, r, **options):
        s = self.scale
        return self.canvas.create_oval((x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s, **options)

    def label(self, x, y, text):
        self.canvas.create_text(x * self.scale, y * self.scale, text=text, fill=TEXT,
                                font=("Segoe UI", -round(3.2 * self.scale)))

    def start_drag(self, name, event):
        self.drag = (name, event.y, self.turns[name])

    def move_drag(self, event):
        if self.drag:
            name, y, turn = self.drag
            self.turn(name, turn + (y - event.y) / 200)

    def wheel(self, event):
        x, y = event.x / self.scale, event.y / self.scale
        for name, (kx, ky) in KNOBS.items():
            if math.hypot(x - kx, y - ky) < 9:
                self.turn(name, self.turns[name] + event.delta / 120 * 0.04)

    def turn(self, name, position):
        self.turns[name] = min(1.0, max(0.0, position))

    def press(self, name):
        if name in self.down:
            return
        self.down.add(name)
        if name in self.effect_switches:
            self.effect_switches[name].press(time.perf_counter())
        elif name == "CLICK":
            self.click_switch.press(time.perf_counter())
        elif name == "LEVEL":
            self.level_button.press(time.perf_counter())
        elif name in STEPS:
            self.repeats[name].press(time.perf_counter())
            self.step(name)
        else:
            on_beat = self.tempo.tap(time.perf_counter(), self.tracked())
            self.send_tempo()
            if on_beat:
                # You tapped to what you heard, and the engine is already that much further
                self.controls.tap_phase = self.player.latency() * (
                    self.tempo.bpm if self.tempo.held else self.tempo.start_bpm) / 60 % 1.0
                self.controls.tap_count += 1

    def tracked(self):
        """The tracked tempo, or None when there is no beat."""
        status = self.engine.status
        return status.tracked_bpm if status.active and self.player.stream else None

    def step(self, name):
        """One step of a - or + button."""
        if name.startswith("VOL") and self.volume_sets_output:
            self.output_db = logic.output_step(self.output_db, STEPS[name])
            self.message_until = 0.0  # show the new gain at once
        elif name.startswith("VOL"):
            self.volume = min(logic.VOLUME_MAX, max(0, self.volume + STEPS[name]))
            self.show(str(self.volume))
        else:
            self.tempo.nudge(STEPS[name], self.tracked())
            self.send_tempo()
            self.message_until = 0.0  # show the new tempo at once
            if self.volume_sets_output:
                self.show(f"{self.tempo.bpm if self.tempo.held else self.tempo.start_bpm:.0f}")

    def show(self, text):
        """Puts text on the display for a second."""
        self.message, self.message_until = text, time.perf_counter() + 1

    def release(self, name):
        self.down.discard(name)
        if name in STEPS:
            self.repeats[name].release()
        elif name == "TAP":
            self.tempo.release()
        elif name in self.effect_switches:
            if self.effect_switches[name].release():
                if name == "DELAY":
                    self.controls.delay_on ^= 1
                else:
                    self.controls.tremolo_on ^= 1
        elif name == "CLICK" and self.click_switch.release():
            self.click_on = not self.click_on
        elif name == "LEVEL" and self.level_button.release():
            if self.volume_sets_output:
                self.volume_sets_output = False
            else:
                self.output_mixed = not self.output_mixed
                self.show("both" if self.output_mixed else "SPLt")

    def send_tempo(self):
        self.controls.held_bpm = self.tempo.bpm
        self.controls.start_bpm = self.tempo.start_bpm
        self.controls.held = self.tempo.held
        self.controls.hint_bpm = self.tempo.hint

    def mouse_release(self, _event):
        self.drag = None
        if self.mouse_down:
            self.release(self.mouse_down)
            self.mouse_down = None

    def mouse_press(self, name):
        self.mouse_down = name
        self.press(name)

    def key_press(self, event):
        name = KEYS.get(event.keysym.lower())
        if name:
            self.cancel_key_release(name)
            self.press(name)

    def key_release(self, event):
        # Holding a key can send release and press pairs, so wait to see if a press follows
        name = KEYS.get(event.keysym.lower())
        if name:
            self.cancel_key_release(name)
            self.waiting[name] = self.root.after(20, lambda: self.release(name))

    waiting = {}

    def cancel_key_release(self, name):
        if name in self.waiting:
            self.root.after_cancel(self.waiting.pop(name))

    # -- Test bench: what is around the pedal --

    def draw_bench(self):
        bench = ttk.Frame(self.root, padding=16)
        bench.grid(row=0, column=2, sticky="n")
        ttk.Label(bench, text="Play into the pedal").pack(anchor="w")
        sources = sorted(p.name for p in RECORDINGS.glob("*.wav")) + [LIVE]
        self.source = ttk.Combobox(bench, values=sources, state="readonly", width=32, takefocus=False)
        self.source.set(next((n for n in sources if "rushing" in n), sources[0]))
        self.source.bind("<<ComboboxSelected>>", self.source_changed)
        self.source.pack(anchor="w", pady=(2, 6))
        row = ttk.Frame(bench)
        row.pack(anchor="w")
        self.play_button = ttk.Button(row, text="Play", command=self.play, takefocus=False)
        self.play_button.pack(side="left")
        ttk.Button(row, text="Power off and on", command=self.power_cycle, takefocus=False).pack(side="left", padx=6)
        ttk.Label(bench, text="Live input: use headphones, or it will howl.").pack(anchor="w", pady=(4, 14))

        ttk.Label(bench, text="Input gain (the trim pot)").pack(anchor="w")
        self.gain = ttk.Scale(bench, from_=0, to=4, value=1, length=230)
        self.gain.pack(anchor="w")

        self.info = ttk.Label(bench, font=("Consolas", 10), justify="left")
        self.info.pack(anchor="w", pady=(14, 14))
        ttk.Label(bench, justify="left", text=(
            "Keys: D delay, T tremolo, Space tap / hold, C click,\nL level.  "
            "Up and down: BPM.  Left and right: volume\n"
            "Knobs: drag up and down, or scroll; double-click for noon\n\n"
            "Beat light: flashes once it has found your beat, or\nwhile the tempo is held\n"
            "Tap / Hold: keep it down 1 s to keep this tempo, or\nto follow you again. Tap 2+ times to set the tempo\nand keep it; keep the last tap down to follow you\n"
            "Click: keep it down 1 s to forget the beat and listen\nagain\n"
            "Playing fast? Set or tap about that tempo first\n\n"
            "Delay or Tremolo: keep it down 1 s to put that effect\nfirst\n"
            "Note for one effect: keep D or T down and turn Note. The\norder only matters when the two notes are different\n\n"
            "Level: press for the output mode. Split: guitar left,\nclick right. Both: guitar and click left,\nclick right\n"
            "Level, kept down 1 s: volume sets the output gain (G),\nuntil you press Level again")).pack(anchor="w")

    def check(self, parent, text, value):
        variable = tk.BooleanVar(value=value)
        ttk.Checkbutton(parent, text=text, variable=variable, takefocus=False).pack(anchor="w")
        return variable

    def source_changed(self, _event):
        self.source.selection_clear()
        self.root.focus_set()
        if self.player.stream:
            self.start()

    def play(self):
        if self.player.stream:
            self.player.stop()
            self.play_button.config(text="Play")
        else:
            self.start()

    def start(self):
        self.error = None
        try:
            self.player.start(self.source.get())
        except (sd.PortAudioError, ValueError, RuntimeError) as problem:
            self.player.stop()
            self.error = str(problem)
        self.play_button.config(text="Stop" if self.player.stream else "Play")

    error = None

    def power_cycle(self):
        playing = self.player.stream is not None
        self.player.stop()
        self.engine.power_cycle()
        self.tempo = logic.Tempo()
        self.settled = logic.SettledTempo()
        self.send_tempo()
        self.controls.delay_on = self.controls.tremolo_on = self.controls.tremolo_first = 0
        self.notes = logic.Notes()
        self.click_on = self.output_mixed = self.volume_sets_output = False
        self.output_db = 0
        if playing:
            self.start()

    # -- Every 16 ms --

    def refresh(self):
        now = time.perf_counter()
        self.tempo.check_hold(now, self.tracked())
        if self.click_switch.check_hold(now):
            self.tempo.listen_again()
            self.controls.reset_count += 1
        else:
            self.tempo.update(self.tracked())
        self.send_tempo()
        if self.level_button.check_hold(now):
            self.volume_sets_output = True
        for name, button in self.repeats.items():
            if button.update(now):
                self.step(name)

        c, status, held = self.controls, self.engine.status, self.tempo.held
        if self.notes.update(self.turns["NOTE"], "DELAY" in self.down, "TREMOLO" in self.down):
            for switch in self.effect_switches.values():
                switch.cancel()
        for name, switch in self.effect_switches.items():
            if switch.check_hold(now):  # the effect that you keep down goes first
                c.tremolo_first = name == "TREMOLO"
                self.show("t-d" if c.tremolo_first else "d-t")
        c.mix, c.feedback = logic.mix(self.turns["MIX"]), logic.feedback(self.turns["FEEDBACK"])
        c.depth = logic.knob(self.turns["DEPTH"])
        c.delay_note, c.tremolo_note = logic.NOTES[self.notes.delay][1], logic.NOTES[self.notes.tremolo][1]
        c.input_gain = self.gain.get()
        c.click_on = self.click_on
        c.click_level = logic.click_level(self.volume)
        c.output_gain, c.output_mixed = logic.output_gain(self.output_db), self.output_mixed

        playing = self.player.stream is not None
        running = bool(playing and (held or status.active))
        locked = playing and logic.locked(status.active, status.state)
        # Compare with the held tempo, or while following with the player's own settled one
        if held or not running:
            self.settled = logic.SettledTempo()
        reference = self.tempo.bpm if held else self.settled.update(now, status.tracked_bpm) if locked else None
        amount = logic.drift(status.tracked_bpm, reference) if reference and locked else None
        slower, faster = self.drift_lights.update(amount)
        # Show the beat when you hear it, not when the engine made it
        phase = status.phase - self.player.latency() * status.bpm / 60
        state = status.state if playing else logic.SILENT
        levels = {
            "DELAY": c.delay_on, "TREMOLO": c.tremolo_on, "HOLD": held, "CLICK": self.click_on,
            "BEAT": logic.beat_light(held, running, state, phase, status.bpm or 120),
            "SLOWER": slower, "FASTER": faster}
        for name, item in self.lights.items():
            self.canvas.itemconfig(item, fill=blend(LIGHT_OFF, LIGHTS[name][2], float(levels[name])))
        for name, item in self.pads.items():
            if name in BUTTONS:
                self.side.itemconfig(item, fill="#6b7280" if name in self.down else "#17181b")
            else:
                self.canvas.itemconfig(item, fill="#80858f" if name in self.down else "#b9bec7")
        for name, item in self.pointers.items():
            (x, y), angle = KNOBS[name], math.radians(-135 + 270 * self.turns[name])
            self.canvas.coords(item, *(self.scale * v for v in (
                x + 2 * math.sin(angle), y - 2 * math.cos(angle),
                x + 7 * math.sin(angle), y - 7 * math.cos(angle))))

        self.show_display(now, held, running, status)
        self.show_info(playing, locked, status, amount, reference)
        self.root.after(16, self.refresh)

    def show_display(self, now, held, running, status):
        if self.player.peak > 0.98:
            self.clip_until = now + 1
        self.player.peak = 0.0
        if now < self.message_until:
            text = self.message
        elif self.volume_sets_output:
            text = f"G{self.output_db:3d}"
        elif now < self.clip_until:
            text = "CLIP"
        elif held:
            text = f"{self.tempo.bpm:.0f}"
        elif not running:
            # Blinks: the effects use this tempo, but it is not from your playing
            text = f"{self.tempo.start_bpm:.0f}" if now % 1 < 0.6 else ""
        elif self.shown.isdigit() and now - self.shown_at < 1:
            return  # once a second is enough, or the last digit flickers
        else:
            text, self.shown_at = f"{status.tracked_bpm:.0f}", now
        self.shown = text
        for digit, character in zip(self.digits, text.rjust(4)):
            for seg, item in digit.items():
                self.canvas.itemconfig(item, fill="#ff3b30" if seg in SEGMENTS[character] else "#240c0d")

    def show_info(self, playing, locked, status, amount, reference):
        if not playing:
            beat = "-"
        elif status.active:
            beat = f"{'locked' if locked else 'stopping'}, {status.tracked_bpm:.1f} bpm"
        else:
            beat = "no playing" if status.state == logic.SILENT else "listening"
        c = self.controls
        self.info.config(text="\n".join((
            f"Beat      {beat}",
            f"Effects   {f'{status.bpm:.1f} bpm' if playing else '-'}",
            f"Held at   {f'{self.tempo.bpm:.1f} bpm' if self.tempo.held else '-'}",
            f"Prefers   near {self.tempo.hint or 100:.0f} bpm{'' if self.tempo.hint else ' (tap or set one to change)'}",
            f"Drift     {f'{amount:+.1%} from {reference:.1f}' if amount is not None else '-'}",
            f"Click     {'on' if self.click_on else 'off'}, volume {self.volume}",
            f"Output    {'both' if self.output_mixed else 'split'}, {self.output_db:+d} dB",
            f"Order     {'tremolo, then delay' if c.tremolo_first else 'delay, then tremolo'}",
            f"Notes     delay {logic.NOTES[self.notes.delay][0]}  tremolo {logic.NOTES[self.notes.tremolo][0]}",
            f"Mix {c.mix:.2f}  Feedback {c.feedback:.2f}  Depth {c.depth:.2f}",
            f"Audio gaps {self.player.late}   Delay to ears {self.player.latency() * 1000:.0f} ms",
            self.error or "")))

    def close(self):
        self.player.stop()
        self.root.destroy()


if __name__ == "__main__":
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)  # or Windows blurs the window
    except (AttributeError, OSError):
        pass
    window = tk.Tk()
    Window(window)
    window.mainloop()
