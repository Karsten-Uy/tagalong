"""Checks that the settings in the C headers are the same as the notebook's."""

import math
import re

import c_driver

SRC = c_driver.ESP32 / "src"


def _read_defines(path):
    return dict(re.findall(r"^#define\s+(\w+)\s+(\S+)", path.read_text(encoding="utf-8"), re.M))


def compare_settings(nb, component, app, private, c_only):
    """Prints every setting that differs. Returns True if they all match.

    app, private: {name in C: name in the notebook}, for app_config.h and for the
                  component's _priv.h
    c_only:       names in the _priv.h that have no match in the notebook
    """
    problems = []
    for path, names in ((SRC / "main" / "app_config.h", app),
                        (SRC / "components" / component / f"{component}_priv.h", private)):
        defines = _read_defines(path)
        defines.update((k, v) for k, v in c_driver.OVERRIDES.items() if k in defines)
        for c_name, model_name in names.items():
            if c_name not in defines:
                problems.append(f"{c_name} is not in {path.name}")
            elif not math.isclose(float(defines[c_name].rstrip("f")), nb[model_name], rel_tol=1e-6):
                problems.append(f"{c_name} is {defines[c_name]}, but {model_name} is {nb[model_name]}")
        if names is private:
            for c_name in sorted(defines.keys() - names.keys() - c_only):
                problems.append(f"{c_name} is new: add it to {component}/compare.py")

    print("settings: FAIL" if problems else f"settings: PASS  {len(app) + len(private)} match")
    for problem in problems:
        print(f"  {problem}")
    return not problems
