"""Loads classes and settings from a notebook in model/, without running all of it."""

import ast
import json
import math
from dataclasses import dataclass
from enum import Enum
from pathlib import Path
from types import SimpleNamespace

import numpy as np

NOTEBOOK = Path(__file__).resolve().parents[2] / "model" / "tempogram.ipynb"
AUDIO_NAMES = {"librosa", "raw_audio"}  # parameter lines that use these load audio: skipped


def _names(node):
    return {n.id for n in ast.walk(node) if isinstance(n, ast.Name)}


def _get_window(name, length):
    """scipy.signal.get_window, for the one window the notebook uses, so scipy is not needed."""
    if name != "hann":
        raise NotImplementedError(f"window {name!r}")
    return 0.5 - 0.5 * np.cos(2 * np.pi * np.arange(length) / length)


class Notebook:
    def __init__(self, classes, path=NOTEBOOK):
        """classes: names of the notebook classes to load, along with every parameter."""
        self._path = path
        wanted = set(classes)
        cells = json.loads(path.read_text(encoding="utf-8"))["cells"]
        sources = ["".join(c["source"]) for c in cells if c["cell_type"] == "code"]
        self._cells = []
        for source in sources:
            try:
                self._cells.append(ast.parse(source).body)
            except SyntaxError:
                pass  # a cell with notebook-only commands
        self.names = dict(np=np, math=math, Enum=Enum, dataclass=dataclass,
                          signal=SimpleNamespace(get_window=_get_window))

        # The parameters: the plain assignments of the cell that sets Fs, and any wanted
        # class in between, as the ones after it can use it
        params = next(cell for cell in self._cells if self._find_assign(cell, "Fs"))
        for node in params:
            if isinstance(node, ast.Assign) and not _names(node) & AUDIO_NAMES:
                self._run(node)
            elif isinstance(node, ast.ClassDef) and node.name in wanted:
                self._run(node)

        # The runner: the cell that puts the whole pipeline together. fx.ipynb has none
        self._runner = next((cell for cell in self._cells if self._find_calls(cell, "tracker", "trackerPll")), [])

        # The classes, without the test code around them
        for cell in self._cells:
            for node in cell:
                if isinstance(node, ast.ClassDef) and node.name in wanted and node.name not in self.names:
                    self._run(node)
        missing = wanted - self.names.keys()
        if missing:
            raise LookupError(f"not in {path.name}: {sorted(missing)}")

    def __getitem__(self, name):
        """A parameter or class, by its name in the notebook."""
        return self.names[name]

    def create(self, variable, class_name):
        """A new object, made with the runner cell's own `variable = class_name(...)` line."""
        found = self._find_calls(self._runner, variable, class_name)
        if len(found) != 1:
            raise LookupError(f"expected one '{variable} = {class_name}(...)', found {len(found)}")
        # The runner calls the sample rate sr. It is loaded with sr=Fs
        return eval(compile(ast.Expression(found[0].value), self._path.name, "eval"),
                    {**self.names, "sr": self.names["Fs"]})

    def _run(self, node):
        exec(compile(ast.Module([node], []), self._path.name, "exec"), self.names)

    @staticmethod
    def _find_assign(cell, name):
        return [node for node in cell if isinstance(node, ast.Assign)
                and any(isinstance(t, ast.Name) and t.id == name for t in node.targets)]

    @classmethod
    def _find_calls(cls, cell, variable, class_name):
        return [node for node in cls._find_assign(cell, variable)
                if isinstance(node.value, ast.Call) and _names(node.value.func) == {class_name}]
