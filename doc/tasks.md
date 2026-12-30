# Tasks

Where the project stands, in three levels:

1. **Area** (a `##` heading): tooling, the firmware, or one app.
2. **High-level task** (a `###` heading): one piece of work in that area.
3. **Subtask** (a checkbox): a step small enough to finish in one sitting.

Every high-level task has the same three parts, in this order:

- **Plan:** the markdown file with its plan, design or setup notes, as a link. It says "none yet" when nothing is written down. Some tasks have more than one.
- **What:** one sentence on what the task is for.
- **Subtasks:** the checkbox list. `[x]` is done, `[ ]` is not done.

When a plan is written but not built, its subtasks stay unchecked. When a plan is added for a task that said "none yet", replace that line with the link.

To add an app, copy the Konpira section, rename it, and delete what doesn't apply.

---

## Tooling: scripts, compiling, flashing

### Asset pipeline
**Plan:** none yet (the packaging step is in [plans/game-packages.md](plans/game-packages.md))

**What:** Turn artwork into the files the screen and the SD card use.
- [x] Convert PNGs to the PPF1 `.bin` format (`convert_png_to_bin.py`)
- [x] Crop and scale a picture to the screen with a picker (`resize_png_to_screen.py`)
- [x] Build every app's assets and copy them to the SD card (`build_assets.py`)
- [ ] Package each app into a zip and write the catalogue (`package_games.py`)
- [ ] Convert in the browser for photo uploads

### Compiling
**Plan:** [Environment Setup in README.md](../README.md) (steps 1-4), [Specification and Design.md](<Specification and Design.md>) (section 4.1, SDK and language)

**What:** Build the firmware the same way on any machine.
- [x] Build the firmware with CMake and the Pico VS Code extension
- [ ] Write down the command-line build (SDK path, toolchain version, board)
- [x] Add the Lua sources to the build (`lib/lua`, Lua 5.4.7)
- [ ] Add the host build of the input and touch logic for laptop tests

### Flashing
**Plan:** [Environment Setup in README.md](../README.md) (step 4, BOOTSEL and the `.uf2`)

**What:** Get a build onto the board, and read its output.
- [ ] Write down how to flash (BOOTSEL and the `.uf2`, or picotool)
- [ ] Add a flash task to `.vscode/tasks.json`
- [ ] Check how to read the USB serial output on macOS

### Tests
**Plan:** [plans/input-library-tasks.md](plans/input-library-tasks.md) (input vectors), [Specification and Design.md](<Specification and Design.md>) (section 4.3, debug and test), [plans/touch-input.md](plans/touch-input.md) (touch vectors), [plans/game-packages.md](plans/game-packages.md) (package vectors)

**What:** Checks that run on a laptop, with no board.
- [x] Python tests for the converter and the crop box (`tests/test_scripts.py`)
- [x] Shared test vectors for the input logic (`tests/input_vectors/`)
- [x] Shared test vectors for touch (`tests/touch_vectors/`), replayed through the C logic. The Python mirror is not written yet
- [ ] Shared test vectors for package manifests and zips

### CI
**Plan:** none yet (the packaging job is described in [plans/game-packages.md](plans/game-packages.md), section 3)

**What:** Build and test on every push.
- [ ] Workflow that builds the firmware and keeps the `.uf2` as an artifact
- [ ] Job that runs pytest
- [ ] Job that builds the packages and updates the `store` release

### Simulator
**Plan:** [simulator/README.md](../simulator/README.md) (what exists now), [plans/lua.md](plans/lua.md) (Lua runner, section 6), [plans/input-library.md](plans/input-library.md) (keyboard source), [plans/touch-input.md](plans/touch-input.md) (mouse source)

**What:** Run games on the laptop with the same engine calls as the firmware.
- [x] Pygame display with the same canvas calls as the firmware
- [ ] Mirror of the input library with keyboard keys
- [ ] Mouse as the touchscreen
- [ ] Lua runner with Lupa (first version done: `simulator/luahost.py` runs the launcher with stand-in input and touch. Still to do: start apps, hot reload, the real input and touch mirrors)
- [ ] Hot reload of Lua files, including the built-in menu files
- [ ] Simulator versions of `system.*`, `settings.*` and `display.set_brightness` for the menu ([spec/main-menu.md](spec/main-menu.md), section 8a)
- [ ] Package installer that follows the same flow as the device

---

## Firmware

### Display
**Plan:** [plans/display-modes.md](plans/display-modes.md), [plans/multicore.md](plans/multicore.md) (blit and frame rate), [Specification and Design.md](<Specification and Design.md>) (section 3.1, screen pins)

**What:** Draw into a canvas and send it to the screen.
- [x] Screen init and full-frame blit with DMA, at 1x and 2x
- [x] Canvas with fill, outline and text, and the five fonts (5x7, 8, 16, 20, 24)
- [x] Proportional fonts: `scripts/font_to_c.py` makes `GFXfont` files from any TTF (Inter 16 and 24 done); `canvas_text_prop` and `canvas_text_width` in C
- [ ] Proportional text in the simulator and the Lua API (`canvas.text` takes only the monospaced fonts today); use Inter24 for launcher titles
- [ ] Antialiased (4-bit) text with a blending draw path, if 1-bit looks too rough on the board
- [x] Guard against a canvas that is too big for the line buffer
- [ ] Two display modes and the global menu
- [ ] Send the frame in bands, so touch can be read between them
- [ ] Sprite blit with the colour key (needed by every app)
- [ ] Send only the changed rectangle, if more frame rate is needed

### Input: buttons and joystick
**Plan:** [plans/input-library.md](plans/input-library.md), [plans/input-library-tasks.md](plans/input-library-tasks.md) (how to split the work), [Specification and Design.md](<Specification and Design.md>) (section 2.2, I/O)

**What:** Turn raw button and stick readings into press, hold and axis values.
- [x] Read the buttons, the power switch and the joystick (`input_hw.c`)
- [x] Logic layer: debounce, press, release, hold, dead zone
- [x] Settle the open decisions (Y-axis sign, update rate, hold time)
- [ ] Tune the numbers on the real stick and buttons

### Input: touch
**Plan:** [plans/touch-input.md](plans/touch-input.md), [Specification and Design.md](<Specification and Design.md>) (section 3.1, touch pins)

**What:** Turn touchscreen readings into position, taps, swipes and a queue of gestures.
- [ ] Read the XPT2046 over `spi1` and the pen interrupt (`touch_hw.c` is written and builds, but has not run on the board)
- [x] Logic layer: debounce, tap and swipe, gesture queue (`touch.c`)
- [ ] Calibration constants
- [ ] Calibration screen that saves to flash

### Lua
**Plan:** [plans/lua.md](plans/lua.md), [Specification and Design.md](<Specification and Design.md>) (sections 4.1 and 4.2)

**What:** Run game scripts on the board through a small engine API.
- [x] Spike built: Lua in the firmware (`lib/lua`), `lua_canvas.c` bindings, `src/spike/bench.lua` run by `lua_spike.c` at startup in both display modes, results over USB serial. The host test `tests/test_lua_canvas.c` passes
- [ ] Run the spike on the board and write the numbers into `plans/lua.md` section 8 (flash is measured: Lua and bindings add about 193 KB, under the 300 KB limit)
- [ ] Core 0 stack: the default is 2 KB in a 4 KB scratch bank, too small for Lua. The spike runs on core 1 with a 16 KB stack. Before the launcher runs for real, give core 0 a bigger stack with a custom linker script, or run Lua on core 1
- [ ] Go or no-go decision
- [ ] Engine functions: `canvas`, `input`, `touch`, `assets`, `time`, `audio`
- [ ] Capped heap and the time limit per frame

### Performance
**Plan:** none yet. Related: [plans/multicore.md](plans/multicore.md) (blit, dirty rectangles, core split), [plans/lua.md](plans/lua.md) (section 3, what runs where; the spike)

**What:** Use the RP2350's hardware to keep frame time low. Measure first (the baseline in Two cores), and do each item only if the numbers ask for it.
- [ ] Fill rectangles by DMA with a fixed read address
- [ ] Let DMA byte-swap the pixels for the display instead of doing it in software
- [ ] Fill, copy and colour-key blit two pixels at a time as 32-bit words
- [ ] Run the blit, fill and Lua VM code from RAM (`__not_in_flash_func`)
- [ ] Put core 0's canvas and core 1's display buffer in different SRAM banks, to avoid bus contention
- [ ] Try the SIO interpolators for scaled sprites and tilemaps
- [ ] Try the DSP instructions (`UQADD8`, `SMLAD`) for alpha blend and brightness
- [ ] Move the display bus to PIO plus DMA, if SPI driving costs too much CPU
- [ ] Try overclocking to 200 MHz or more, and check heat and power
- [ ] Choose compiler flags: `-O2` for the engine, Lua assertions off

### Two cores
**Plan:** [plans/multicore.md](plans/multicore.md)

**What:** Split the work between the two processor cores without corrupting shared hardware.
- [ ] Baseline measurements
- [ ] Move the display to core 1
- [ ] One owner for the shared SPI bus

### SD card and storage
**Plan:** [plans/multicore.md](plans/multicore.md) (sharing the SPI bus, section 6)

**What:** Read and write files on the card, next to the screen on the same bus.
- [x] FAT file system driver on the shared SPI bus (FatFs plus `sd_spi.c`, written, not run on the board)
- [ ] Load assets from `games/<name>/assets/`
- [ ] Benchmark SD reads on the board: time a 38 KB (half-res) and a 150 KB (full-res) read, with the screen idle and while a blit is running, at the SPI speed the card allows. Decides whether backgrounds can be loaded per level, or must stay in RAM or flash
- [ ] Save files that survive power-off

### Audio
**Plan:** [spec/audio-assets.md](spec/audio-assets.md) (file format and converter). Related: [Specification and Design.md](<Specification and Design.md>) (section 3.1, GP7 PWM to the amplifier), [plans/multicore.md](plans/multicore.md) (section 4, where it runs)

**What:** Play sounds and music for games.
- [x] Draft the sound file format (`PSF1`) and the converter spec
- [ ] `scripts/convert_audio.py` (needs `ffmpeg`), `sound/` folders in `build_assets.py`, and `tests/test_audio.py`
- [ ] `read_snd()` and sound playback in the simulator (`pygame.mixer`)
- [ ] `PSF1` loader in C with a host test
- [ ] Choose how sound is played (PWM or other): the spec leans to PWM by DMA, 8 or 10 bit, to be tried on the board
- [ ] `audio` functions for Lua
- [ ] Add the audio library back to the build

### Power
**Plan:** [Specification and Design.md](<Specification and Design.md>) (section 2.3), [plans/multicore.md](plans/multicore.md) (phase 6)

**What:** Switch off safely and keep standby current low.
- [ ] Soft power-off sequence
- [ ] Measure the standby current

### Launcher
**Plan:** [plans/display-modes.md](plans/display-modes.md) (global menu, section 4)

**What:** List the installed games, start one, and always offer the global menu.
- [x] Launcher screen: app cards with splash images, menu bar with a round middle button, focus ring, colours from theme files (runs in the simulator)
- [ ] Settings and about screens behind the two outer bar buttons (placeholders for now)
- [ ] Saved theme choice, and a way to pick a theme
- [ ] Draw the launcher on the board: needs the Lua spike, and the C engine functions behind `canvas.round_rect`, `fill_round_rect`, `round_corners` and `draw_sprite_scaled` are in `canvas.c` and `sprite.c` but not yet bound to Lua
- [ ] List the installed games and start one
- [ ] Refuse a game whose `api` level is too high
- [ ] Menu button always opens the global menu
- [x] Boot firmware that finds the launcher on the SD card, checks it, runs it and shows a fault screen when it cannot (builds, host-tested where possible, NOT run on the board): [spec/boot.md](spec/boot.md), work list in section 7
- [ ] Write the launcher, the global menu and the settings screens in Lua. C only latches the Menu button and hands over (rule in [plans/lua.md](plans/lua.md), section 1)
- [ ] Give the menu its own small Lua state and heap budget, separate from the app's
- [ ] One switch path for every way out of an app: `quit()` (with a time limit), close the state, stop audio, re-divide the pool, start the next app
- [ ] Menu button always wins: check between frames, from the instruction-count hook, and with a watchdog as the last resort
- [ ] Test with an app stuck in a Lua loop, and one stuck in a blocking C call

### Logs
**Plan:** [spec/logs-app.md](spec/logs-app.md)

**What:** A log of faults, errors and events on the card, and an app that lists the entries and shows one in full.
- [x] Quick spec
- [ ] Log core in C, `log.*` Lua API, and the events from the spec's section 3
- [ ] `logs.lua`: list, filter, detail view, touch
- [ ] Launcher banner that points to the logs after an app error

### Wi-Fi and online
**Plan:** none yet

**What:** Photo upload, time and weather over the home network.
- [ ] Wi-Fi library back in the build, and joining a home network
- [ ] Access-point mode for first-time setup, started by an app, with a connect screen and a QR code for the address ([spec/hotspot.md](spec/hotspot.md))
- [ ] Web server and the text entry page, with a DHCP server copied from pico-examples ([spec/remote-text-entry.md](spec/remote-text-entry.md))
- [ ] `system.web(on)`, `on_request(name, args)` and the app `web/index.html` rule ([spec/lua-app-package.md](spec/lua-app-package.md), section 3), with the 503-while-paused rule
- [ ] Shared text-check vectors (`tests/textfield_vectors/`) run by both the C server and the Lua text field
- [ ] Photo upload page and a safe write to the card
- [ ] Import and export of Wi-Fi, settings and an app list through a `setup/` folder on the SD card, from the settings menu ([spec/sd-setup.md](spec/sd-setup.md))
- [ ] Time from the internet and a weather screen
- [ ] TLS and the redirect test on the board

### Game downloads
**Plan:** [plans/game-packages.md](plans/game-packages.md)

**What:** Install and update games from a GitHub release.
- [ ] Streaming unzip to a temporary folder, then swap
- [ ] Hash and path checks
- [ ] Store screen: list, install, update, delete

---

## App: Konpira fune fune

### Design
**Plan:** none yet (what an app declares is in [plans/display-modes.md](plans/display-modes.md), section 5)

**What:** Decide how the game plays and how the player controls it.
- [ ] Write down how the game plays and how it ends
- [ ] Choose the display mode (the art is 160x120 style, half resolution)
- [ ] Decide the controls: buttons, joystick, or touch

### Art
**Plan:** none yet

**What:** Every picture the game needs, in the converted format.
- [x] Garden background
- [x] Cup in seven rotation frames (0, 20, 40, 60, 300, 320, 340 degrees)
- [x] Pill button, and its pressed and yellow versions
- [ ] Check that every PNG has a converted `.bin` (the yellow button files are missing from `assets/`)
- [ ] Any other sprites the design needs

### Game logic
**Plan:** [plans/lua.md](plans/lua.md) (the Lua API)

**What:** The rules, written as a Lua script.
- [ ] Main loop: `init`, `update`, `draw` in Lua
- [ ] Turn and score rules
- [ ] Cup movement using the rotation frames
- [ ] Win and lose screens

### Input
**Plan:** [plans/input-library.md](plans/input-library.md), [plans/touch-input.md](plans/touch-input.md)

**What:** Connect the player's controls to the game's actions.
- [ ] Map the buttons or the stick to the game's actions
- [ ] On-screen buttons that use touch

### Sound
**Plan:** none yet

**What:** The sounds and music the game plays.
- [ ] List the sounds and music the game needs
- [ ] Add them once `audio` exists

### Packaging
**Plan:** [plans/game-packages.md](plans/game-packages.md)

**What:** Get the game onto the simulator, the board and the catalogue.
- [ ] `manifest.yaml` with name, version, API level, resolution and file list (see doc/spec/lua-app-package.md)
- [ ] Run it on the simulator
- [ ] Run it on the board
- [ ] Publish it to the catalogue
