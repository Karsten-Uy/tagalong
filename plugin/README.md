# Tempo Flow

The pedal's tempo tracker as a VST3 plugin and a Windows program. Once the TODOs are
filled in, it passes the audio through unchanged, and shows the tempo, whether it is
locked, and the input level. The effects and the pedal's controls are not in it yet.

It compiles the firmware's own files from [esp32/src/components](../esp32/src/components),
with the settings in [app_config.h](../esp32/src/main/app_config.h).

## Fill in the TODOs

`src/` builds as it is, but only passes the audio through. The steps are numbered:

| TODO | File | Check it with |
| --- | --- | --- |
| 1 to 5 | `src/BeatFollower.cpp` | The [test](#test), which fails until they are done |
| 6 to 9 | `src/PluginProcessor.cpp` | A breakpoint in `processBlock` |
| 10 to 16 | `src/PluginEditor.cpp` | The standalone program |

`solution/` has a finished version of these three files. It is not compiled.

## Build

Needs Visual Studio's C++ tools, because JUCE does not support MinGW. In the Visual Studio
Installer, choose **Desktop development with C++**. From the repo root:

```
cmake -S plugin -B plugin/build -G "Visual Studio 18 2026"
cmake --build plugin/build --config Debug
```

`-G` matters: without it, CMake may pick MinGW. The first run downloads JUCE. The results are in `plugin/build/TempoFlow_artefacts/Debug`.
Use `Release` in both for a faster one, to play with:

- `Standalone/Tempo Flow.exe`
- `VST3/Tempo Flow.vst3`: copy this folder to `C:\Program Files\Common Files\VST3`, then
  rescan the plugins in the DAW

## Use

- **Standalone:** the input is muted at first, so that speakers cannot howl. Put on
  headphones, then turn off **Mute audio input** in Options > Audio/MIDI Settings. Choose
  ASIO there if you have an audio interface.
- It needs about 8 s of playing before it shows a tempo.
- If it stays on "No playing", the input is too quiet (`TRACKER_ON_LEVEL`).

## Test

The tracker and everything around it that is not JUCE, on made-up audio. After a build:

```
ctest --test-dir plugin/build -C Debug --output-on-failure
```

It works with MinGW too, without JUCE:

```
cmake -S plugin -B plugin/build/mingw -G Ninja
cmake --build plugin/build/mingw
ctest --test-dir plugin/build/mingw --output-on-failure
```

## Files

| File | What it does |
| --- | --- |
| `src/BeatFollower` | Runs the firmware's components. Handles any block size, and sample rates up to 192 kHz |
| `src/PluginProcessor` | Audio in and out |
| `src/PluginEditor` | The window |

## Licence

JUCE is AGPLv3 or commercial. Read [its licence](https://github.com/juce-framework/JUCE/blob/master/LICENSE.md)
before giving the plugin to anyone.
