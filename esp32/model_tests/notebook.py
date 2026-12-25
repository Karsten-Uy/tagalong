"""Loads classes and settings from model/tempogram.ipynb, without running the whole notebook."""

import ast
import json
import math
from dataclasses import dataclass
from enum import Enum
from pathlib import Path

import numpy as np

NOTEBOOK = Path(__file__).resolve().parents[2] / "model" / "tempogram.ipynb"
AUDIO_NAMES = {"librosa", "raw_audio"}  # parameter lines that use these load audio: skipped


def _names(node):
    return {n.id for n in ast.walk(node) if isinstance(n, ast.Name)}


class Notebook:
    def __init__(self, classes):
        """classes: names of the notebook classes to load, along with every parameter."""
        cells = json.loads(NOTEBOOK.read_text(encoding="utf-8"))["cells"]
        sources = ["".join(c["source"]) for c in cells if c["cell_type"] == "code"]
        self._cells = []
        for source in sources:
            try:
                self._cells.append(ast.parse(source).body)
            except SyntaxError:
                pass  # a cell with notebook-only commands
        self.names = dict(np=np, math=math, Enum=Enum, dataclass=dataclass)

        # The parameters: the plain assignments of the cell that sets Fs
        params = next(cell for cell in self._cells if self._find_assign(cell, "Fs"))
        for node in params:
            if isinstance(node, ast.Assign) and not _names(node) & AUDIO_NAMES:
                self._run(node)

        # The classes, without the test code around them
        wanted = set(classes)
        for cell in self._cells:
            for node in cell:
                if isinstance(node, ast.ClassDef) and node.name in wanted:
                    self._run(node)
        missing = wanted - self.names.keys()
        if missing:
            raise LookupError(f"not in {NOTEBOOK.name}: {sorted(missing)}")

    def __getitem__(self, name):
        """A parameter or class, by its name in the notebook."""
        return self.names[name]

    def create(self, variable, class_name):
        """A new object, made with the notebook's own `variable = class_name(...)` line."""
        found = [node for cell in self._cells for node in self._find_assign(cell, variable)
                 if isinstance(node.value, ast.Call) and _names(node.value.func) == {class_name}]
        if len(found) != 1:
            raise LookupError(f"expected one '{variable} = {class_name}(...)', found {len(found)}")
        # The runner cell calls the sample rate sr. It is loaded with sr=Fs
        return eval(compile(ast.Expression(found[0].value), NOTEBOOK.name, "eval"),
                    {**self.names, "sr": self.names["Fs"]})

    def _run(self, node):
        exec(compile(ast.Module([node], []), NOTEBOOK.name, "exec"), self.names)

    @staticmethod
    def _find_assign(cell, name):
        return [node for node in cell if isinstance(node, ast.Assign)
                and any(isinstance(t, ast.Name) and t.id == name for t in node.targets)]
