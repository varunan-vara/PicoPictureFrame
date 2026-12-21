# Spec: CI pipeline

Status: draft. Nothing here is implemented. This file defines what the pipeline checks and how it is laid out. The host-testable code split it relies on is in [../plans/input-library.md](../plans/input-library.md). The Lua build flags are in [../plans/lua.md](../plans/lua.md). The manifest it validates is in [lua-app-package.md](lua-app-package.md).

The pipeline runs on GitHub Actions. Every check also runs on a laptop with the same commands, so a failure in CI can be reproduced locally.

## 1 - Goals and non-goals

Goals:

- Every pull request proves that the Python tools pass their tests, the hardware-free C and Lua code passes its tests, and the firmware still compiles and links for the `pico2_w` board.
- Performance regressions in the per-pixel engine functions are visible.

Non-goals:

- Anything that needs the board: timing on the RP2350, real ADC and button behaviour, display and SD faults. These stay manual.
- Deploying or releasing. Building packages and the catalogue is in [../plans/game-packages.md](../plans/game-packages.md).

## 2 - Rule for the code: host-testable C

C code is tested on the laptop only if it calls no Pico SDK function. So each library is split in two files, as `input.c` and `input_hw.c` already are:

- the logic file: no `pico/` or `hardware/` includes, takes plain data in and gives plain data out;
- the hardware file: the SDK calls, kept as thin as possible, covered only by the firmware build (stage 4).

A new C library that breaks this rule cannot be added to the host test target.

## 3 - Stages

| # | Stage | Runs on | Gates the merge |
|---|-------|---------|-----------------|
| 1 | Python | every PR | yes |
| 2 | Host C tests | every PR, after 1 | yes |
| 3 | Benchmarks | main and nightly | no, warns |
| 4 | Firmware build | every PR, after 1 | yes |
| 5 | Lua | every PR, after 1 | yes |

Stage 1 runs first and is the quickest. Stages 2, 4 and 5 then run in parallel.

### 3.1 - Python

- Install with `pip install --group tools --group test` (see `pyproject.toml`), then run `pytest`.
- Lint with ruff.
- Tests that need tkinter or pygame skip themselves when it is missing. CI does not install them, so those tests are not covered there (see section 6).

### 3.2 - Host C tests (Google Test)

- A top-level CMake project, `tests/host/CMakeLists.txt`, builds the logic files natively with the runner's compiler. It does not use the Pico SDK.
- GoogleTest comes from `FetchContent`, pinned to a release tag.
- Test files are C++ and include the C headers inside `extern "C"`.
- The input vectors are replayed by one parameterised test (`TEST_P`) that takes every CSV in `tests/input_vectors/`, format in `FORMAT.md`. A new CSV is a new test case with no code change.
- Built with `-Wall -Wextra -Werror` and run once with AddressSanitizer and UndefinedBehaviorSanitizer.
- Run with `ctest --output-on-failure`.
- The current `PicoFirmware/tests/test_input.c` and `tests/test_input.py` are removed once the replay test passes the same vectors.

### 3.3 - Benchmarks (Google Benchmark)

- A second target in the same CMake project, built in Release mode, covers the per-pixel engine functions: fills, blits, RGB565 conversion and text drawing.
- Results are saved as JSON. CI compares them against a baseline file on the main branch, using Google Benchmark's `compare.py`.
- A slowdown of more than 20% on any benchmark prints a warning in the job summary. It does not fail the build, because shared runners are noisy.
- Host timings say nothing about RP2350 speed. Only the change between commits means anything. Real frame times are measured on the board, see [../plans/display-modes.md](../plans/display-modes.md).

### 3.4 - Firmware build

- Toolchain: `arm-none-eabi-gcc`, CMake, and Pico SDK 2.2.0 pinned to its tag, with submodules. The SDK and toolchain are cached between runs.
- Configure and build `PicoFirmware` for `pico2_w`.
- Pass if it links and produces the `.uf2`.
- Print flash and RAM use from the `.elf` and fail if either goes over the budget in `ci/size-budget.txt`. The RAM budget protects the frame-buffer plan in [../plans/display-modes.md](../plans/display-modes.md).
- Upload the `.uf2` as a build artifact so a PR can be flashed without building.

### 3.5 - Lua

- Build Lua 5.4 on the host with `LUA_32BITS`, the same flag as the firmware.
- Syntax check every `apps/**/*.lua` with `luac -p`, and lint with luacheck.
- Binding tests (GoogleTest, in the host project): load the real Lua and call the `input.*` and `canvas.*` bindings against the logic layer. This catches a wrong argument count, a wrong return type or a missing function without a board.
- Manifest check: a Python script (`scripts/check_apps.py`) validates each `apps/*/manifest.yaml` against [lua-app-package.md](lua-app-package.md) and fails on a missing file or a bad field. It has its own test in stage 1.
- Cross-compiling Lua for the Pico is covered by stage 4 once Lua is part of the firmware build. There is no separate step for it.

## 4 - Layout in the repo

```
.github/workflows/ci.yml   the stages above as jobs
tests/host/                CMake project, GoogleTest and Benchmark sources
tests/input_vectors/       replay data (exists)
ci/size-budget.txt         flash and RAM limits for stage 4
ci/bench-baseline.json     benchmark baseline for stage 3
scripts/check_apps.py      manifest and file check for stage 5
```

## 5 - Running it locally

```
pytest                                          # stage 1
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host   # stages 2 and 5 (bindings)
./build/host/bench                              # stage 3
cmake -S PicoFirmware -B PicoFirmware/build && cmake --build PicoFirmware/build   # stage 4
```

Exact target names are set when the CMake project is written.

## 6 - Known gaps

- tkinter and pygame code (the picker and the simulator) is not exercised in CI. The simulator could run headless with `SDL_VIDEODRIVER=dummy` later.
- Nothing runs on real hardware. A board on a self-hosted runner is possible but is not planned.
- The benchmark baseline must be regenerated on purpose when a speedup or an accepted slowdown lands.
