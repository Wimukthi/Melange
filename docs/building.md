# Building from source

[Documentation](README.md) › Building from source

Melange is C++20 with the Windows SDK only: Win32, Direct2D, DirectWrite and WIC. There are no other libraries to
fetch.

## What you need

| Tool | For |
|---|---|
| Visual Studio 2026 (or its Build Tools) with *Desktop development with C++* | the MSVC compiler and the Windows SDK |
| CMake 3.25 or later and Ninja | the build (both come with Visual Studio) |
| Python 3 (`py`) | the lint step and the picture checks |
| Inno Setup 6 | only to make the installer |
| ngspice 47 | only to make new reference results |

## Build and test

`check.cmd` configures, builds and tests in one go. It keeps the build output outside the source folder, in
`C:\QwenProjects\Melange-build` unless you set `MELANGE_BUILD`:

```powershell
$env:MELANGE_BUILD = "C:\Build\Melange"
```

```powershell
.\check.cmd all
```

The same checks in a fraction of the time, with one build and then every test program at once:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\check_fast.ps1
```

`check.cmd` finds Visual Studio's build environment by itself when it is run from a plain prompt.

Each stage can be run alone, optionally with a test-name filter:

| Stage | Builds and runs |
|---|---|
| `sparse` | the sparse matrix tests |
| `sim` | the simulator: devices, digital parts, robustness |
| `analysis` | analyses, SPICE reading, the library, the ngspice reference decks, measurements, stepping, Monte Carlo, noise, TF, Fourier, sensitivity |
| `sch` | schematics, files, sheets, SPICE export, KiCad and LTspice import |
| `logic` | the editor and application logic |
| `ui` | the window's layout and behaviour, menus, panels, settings, export, updates |
| `app` | `Melange.exe`, then renders the reference pictures and checks them |
| `all` | all of the above, in that order |

```powershell
.\check.cmd ui palette
```

The build copies `lib`, `kinds`, `examples`, `schemes` and `layouts` beside `Melange.exe`, so the program in the build folder runs as it
is.

`melange_bench.exe`, built beside the tests, times how fast each example simulates (`all` or a name filter, then the
number of screens; `--ghosts` runs every example in Real mode with eight real builds beside it, `--bode` times the AC
sweep instead, `--frames` compares the live run on the window's thread with the run on its own thread, the screens
number then making the time base that many times longer, `--profile` prints where the time went in a build with debug
information):

```powershell
C:\QwenProjects\Melange-build\melange_bench.exe all 10
```

Before every build, `tools\lint.py` checks the code rules below; a violation stops the build.

## Making the installer

```powershell
.\check.cmd app
```

```powershell
.\installer\build.ps1
```

This writes `MelangeSetup-<version>-x64.exe`. To release a version: raise `MELANGE_VERSION` in `src\app\version.h`,
build, make the installer, and put it on a GitHub release tagged `v<version>`. The updater in the program checks the
SHA-256 that GitHub gives for it.

## Project layout

```text
Melange/
├── src/
│   ├── core/          the simulator and schematics: no Windows headers, no global state
│   │   ├── sim_*.cpp      devices, solver, analyses, SPICE reader and writer, digital engine
│   │   └── sch_*.cpp      schematic files, netlists, sheets, KiCad and LTspice import
│   └── app/           the Windows program: editor, engine driver, layout, rendering, windows
├── tests/             unit tests, ngspice reference decks (tests/reference), reference pictures
├── lib/               the part library (SPICE text)
├── examples/          the example circuits (.ohm)
├── schemes/           the colour schemes (.ini)
├── layouts/           the layouts of the View menu (.ini)
├── kinds/             the kinds of components the component window asks about (.txt)
├── installer/         Inno Setup script and build script
├── tools/             lint, reference-result maker, picture checks
├── docs/              this documentation
├── SPEC.md            the full technical specification
└── ROADMAP.md         what was built, phase by phase
```

## Code rules

These are checked by `tools\lint.py` or by review:

- Every source file stays under **18,000 bytes**; split by topic before one gets big.
- The core (`src/core`) has **no Windows headers and no global mutable state**, so two analyses can run at the same
  time on different threads.
- **No warnings** at /W4. Readable code, short functions, a comment where the reason is not obvious. No placeholders,
  no TODOs, no special cases that only satisfy a test.
- The program never starts processes, deletes files or touches the registry. Only the updater
  (`window_update.cpp`) and the question to an AI service (`window_ai.cpp`) may use the network. `tools\ask_check.py`
  checks the second against a stand-in on this computer; it is part of `check_fast.ps1`.
- Source files are found by name: simulator `src/core/sim_*.cpp`, schematics `src/core/sch_*.cpp`, the program
  `src/app/*.cpp`. Tests are listed in `CMakeLists.txt`.
- Headers whose first line says FIXED CONTRACT or FIXED DESIGN are interfaces that do not change.
- Parts, kinds of components, examples, schemes and layouts are **files**, never compiled in.
- A new model or analysis is finished only when an ngspice reference deck for it passes.

## The pictures in these documents

`py -3 -I tools\doc_shots.py` retakes them all with the built program in under a minute, and
`py -3 -I tools\doc_shots.py results-ac hero` only those named. Run it after a change to the look of the program. The
last few are pictures of the real window, so the screen must not be locked. The circuits made only for a picture are in
`tools\doc-shots`.

`py -3 -I tools\examples_doc.py` writes [examples.md](examples.md) from the example files. Run it after adding or changing
an example; it names those that have no picture yet.

## Adding a part type

A part type is one entry in `partTypes()` (its name, title, id prefix, pins and parameters), one device class in its
own `sim_dev_*.cpp`, a symbol and its pin positions. The properties panel, the mouse wheel, the file format and
validation all follow from the table. See [SPEC.md](../SPEC.md) for the details.
