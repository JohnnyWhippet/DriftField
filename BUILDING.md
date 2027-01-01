# Building Driftfield

Driftfield is built and tested on **Windows 11, 64-bit**. macOS and Linux have not been tried, and
the library and preset folders are Windows paths.

## What you need

| Tool | Version | Notes |
|---|---|---|
| Visual Studio, or Build Tools for Visual Studio | 2026 (tested) | Select the **Desktop development with C++** workload, which includes the compiler and Windows SDK. |
| CMake | 3.22 or newer | Visual Studio 2026 needs CMake 4.2 or newer. Get it from [cmake.org](https://cmake.org/download/) and let the installer add it to your PATH. |
| Git | any recent | [git-scm.com](https://git-scm.com/download/win). Used to get the source and JUCE. |
| JUCE | 8.0.8 | See below. There is nothing to install. |

An internet connection is needed once, to get JUCE. The VST3 SDK comes inside JUCE.
Older Visual Studio releases such as 2022 may work but have not been tested.

## Getting JUCE

Pick one. All three use the CMake project as it is; you do not need the Projucer.

**1. Automatic (simplest).** Do nothing. If there is no `JUCE` folder in the project, the first
configure downloads JUCE 8.0.8 into `build\_deps`. Deleting `build` means downloading it again.

**2. A copy inside the project.** Survives deleting `build`. From the project folder:

```bat
git clone --depth 1 --branch 8.0.8 https://github.com/juce-framework/JUCE.git JUCE
```

**3. A copy you already have elsewhere:**

```bat
cmake -S . -B build -A x64 -DJUCE_DIR_LOCAL=C:\path\to\JUCE
```

## Build

From the project folder, in a Command Prompt:

```bat
build.bat
```

which is the same as:

```bat
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

The first build takes several minutes. It produces:

| What | Where |
|---|---|
| VST3 plugin | `build\Driftfield_artefacts\Release\VST3\Driftfield.vst3` |
| Standalone app | `build\Driftfield_artefacts\Release\Standalone\Driftfield.exe` |

To build only the plugin, add `--target Driftfield_VST3` to the second command.

## Install the plugin

Copy the whole `Driftfield.vst3` folder to `C:\Program Files\Common Files\VST3` (this needs
administrator rights), or to any other folder your DAW scans. Close the DAW first when replacing an
older copy.

The Microsoft C++ runtime is linked into the plugin, so no redistributable package is needed.

## Tests

The tests render audio offline and save pictures of the panel. They open no audio or MIDI device,
and keep their library and presets inside the output folder.

```bat
cmake -S . -B build -A x64 -DDRIFTFIELD_TESTS=ON
cmake --build build --config Release --target render_test
build\Release\render_test.exe test-output
```

The last line should read `0 failure(s)`. To also load and import every wavetable in a folder of
your own, add that folder: `render_test.exe test-output C:\path\to\wavetables`.

## Source layout

| File | Contents |
|---|---|
| `src/Processor.*` | Parameters, MIDI and audio callback, saving, presets |
| `src/Layer.*` | Voices, synth and sample layers, file and wavetable loading |
| `src/Grain.cpp` | The granular layer |
| `src/Dsp.h` | Envelopes, LFOs, filter |
| `src/Wavetables.h` | Built-in wavetables, calculated at start-up |
| `src/Library.h` | Imported wavetable library, including its folder |
| `src/Presets.h` | Factory presets and the user preset folder |
| `src/Editor.*` | The interface |
| `test/render_test.cpp` | Offline tests |

Two things to keep to when changing the code: saved projects store menu choices by position, so only
add to the **end** of a list; and factory preset names are stored in projects, so don't rename them.

## Troubleshooting

- **`cmake` is not recognised:** install CMake and open a new Command Prompt.
- **CMake does not know `Visual Studio 18 2026`, or finds no compiler:** update CMake to 4.2 or
  newer, and check that the C++ workload is installed.
- **Errors after moving the project or changing tools:** delete the `build` folder and start again.
- **The build cannot write `Driftfield.vst3`:** a DAW has the file open. Close it.
- **The DAW does not list Driftfield:** rescan, and check that the scanned folder contains the
  whole `Driftfield.vst3` folder.

## The standalone app and audio drivers

The standalone uses DirectSound only (`JUCE_WASAPI=0` in `CMakeLists.txt`). On one laptop with a
Realtek SoundWire driver, opening the device through WASAPI stopped all system audio until a reboot.
This setting has no effect on the plugin, where the DAW handles audio. If you remove it and system
audio stops, close Driftfield and try this in PowerShell **as administrator** (untested as a cure):

```powershell
Restart-Service AudioEndpointBuilder -Force; Start-Service Audiosrv
```

Otherwise, reboot.

## Licences

Driftfield's own code is licensed under the [AGPLv3](LICENSE). If you distribute it, or a changed
version of it, including as a built plugin, you must make the matching source available under the
same licence.

It is built on:

- **JUCE**, available under the [AGPLv3](https://www.gnu.org/licenses/agpl-3.0.en.html) or a
  [commercial JUCE licence](https://juce.com/legal/juce-8-licence/).
- **VST3 SDK** (bundled with JUCE), available under Steinberg's VST3 licence or the GPLv3. VST is a
  trademark of Steinberg Media Technologies GmbH.

Driftfield uses JUCE under the AGPLv3 and the VST3 SDK under the GPLv3, which may be combined.
