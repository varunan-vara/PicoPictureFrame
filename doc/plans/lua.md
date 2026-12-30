# Plan: Lua for game code

Status: proposal. Not decided. The go / no-go is the spike in section 8. The other documents under `doc/` already describe the Lua direction (section 11), so they need reverting if the spike fails.

## 1 - Idea

Games are written in Lua. The firmware is a C engine (display, input, audio, assets) that embeds a Lua interpreter and exposes its functions to the scripts. On the desktop, the same scripts run in the pygame simulator through the Lupa library, which calls Python versions of the same functions.

Language split:

| Kind of code | Language | Why |
| --- | --- | --- |
| Firmware engine: display driver, canvas, input, audio, asset loading | C | Needs speed and direct hardware access |
| Game and menu logic | Lua | Same files run on the Pico and on the laptop, easy to edit, can load from the SD card without reflashing |
| Build and asset scripts (`convert_png_to_bin`, `build_assets`, `resize_png_to_screen`) | Python | Pillow, pathlib and argparse already do the hard parts |
| Desktop simulator | Python (pygame + Lupa) | Runs the Lua scripts against Python versions of the engine functions |

The scripts stay in Python on purpose. Lua's standard library has no image decoding, folder listing or argument parsing, so a Lua version of `convert_png_to_bin.py` needs its own PNG decoder (a trial one was longer by itself than the whole 102 line Python script) plus shell calls for `ls` and `mkdir`. Lua is for the code that runs inside the engine, not for tooling.

**Rule: C is only for low-level hardware interaction.** Everything the user sees or navigates is Lua, using the same API as games: the launcher and main menu, the global menu overlay (Resume, Main menu), settings screens, and the user-facing side of the power-off flow. C holds only what talks to hardware or has a hard deadline: drivers, the display pipeline, input sampling (including latching the Menu button), audio, SD and storage access, and the per-pixel engine functions Lua calls. New menu or UI features are written in Lua. If one needs something the API lacks, add a small C function to the API rather than writing the feature in C.

The firmware folder is called `PicoFirmware`, not after the menu, because it will hold more than games.

## 2 - Architecture

```
game scripts     main.lua, game.lua, ...        (same files on Pico and desktop)
   |
Lua API          canvas.*, input.*, audio.*, assets.*, time.*
   |
engine           Pico: C (canvas.c, input.c, display.c, ...)
                 Desktop: Python (picodisplay.py, picoinput.py) registered into Lupa
```

The Lua API is the contract. A game never touches pygame, the Pico SDK or a core number (see `multicore.md`, principle 1).

## 3 - What runs where

Lua is an interpreter, so on a 150 MHz core it is for decisions, not pixels.

- **In Lua:** game state, movement, collision, scoring, menus, scripted sequences (coroutines are good for these).
- **In C, called from Lua:** anything per pixel or per tile. Fills, sprite blits with colour key, tilemap and background draws, text, scrolling. The Lua script makes a few hundred calls per frame, and each call does a lot.
- **Rule of thumb:** no loop in Lua that touches every pixel of the canvas. The benchmark's per-pixel checkerboard in `main.c` becomes one C function (`canvas.checker(...)` or a tilemap).

## 4 - Lua build settings

- **Version:** Lua 5.4, vendored as source into `PicoFirmware/lib/lua/` (MIT licensed, no official Pico port). Homebrew currently installs Lua 5.5, which is fine for the standalone tools but not the target. Lupa should use its Lua 5.4 build.
- **`LUA_32BITS`:** 32-bit integers and single-precision floats. The RP2350's FPU handles 32-bit floats only, and doubles would run in software.
- **Libraries opened:** base, table, string, math, coroutine. Leave out `io`, `os` and `debug` (no filesystem yet, and scripts shouldn't reach the hardware). Provide our own `require` that loads from the SD card or an embedded table.
- **Heap:** one custom allocator with a fixed budget (for example 64 KB, tune it), so a leaking script fails with "out of memory" instead of crashing the firmware.
- **Garbage collector:** incremental or generational mode, with a small step each frame, to avoid long pauses. Scripts reuse tables rather than allocating per frame.
- **Where it runs:** core 0 only. A `lua_State` is not thread-safe and is never touched by core 1.
- **Getting scripts onto the device:** the first version embeds the scripts in flash as C strings (generated at build time). Loading from the SD card needs a FAT driver on the shared SPI bus, which doesn't exist yet. Do that as a later phase.

### What gets built in, and what it costs

Lua is not a library you import into the Pico SDK. It is about 25 plain C files that you copy into `lib/lua/` and compile as a static library inside the same CMake project.

- **Files to compile:** the core (`lapi`, `lcode`, `lctype`, `ldebug`, `ldo`, `lfunc`, `lgc`, `llex`, `lmem`, `lobject`, `lopcodes`, `lparser`, `lstate`, `lstring`, `ltable`, `ltm`, `lundump`, `lvm`, `lzio`), the auxiliary library `lauxlib`, and the standard libraries you keep: `lbaselib`, `ltablib`, `lstrlib`, `lmathlib`, `lcorolib`. Leave out `lua.c`, `luac.c`, `liolib`, `loslib`, `loadlib`, `ldblib`.
- **From the toolchain, no extra work:** the C standard library that comes with the Pico SDK (newlib: `stdio`, `stdlib`, `string`, `setjmp`, `math`). Lua uses `setjmp` for error handling and `snprintf` to turn numbers into text.
- **CMake:** `add_library(lua STATIC ...)`, the compile definition `LUA_32BITS`, and `target_link_libraries(PicoFirmware lua)`. Instead of `luaL_openlibs`, open only the five libraries above, and create the state with your own allocator (`lua_newstate`) so the heap is capped.

Rough costs. These are estimates from experience with Lua on similar microcontrollers, not measurements on this board, and the spike (section 8) replaces them with real numbers.

| Cost | Estimate | Notes |
| --- | --- | --- |
| **Storage (flash)** | about 100-200 KB for the interpreter, compiled for size | Out of 4 MB on the Pico 2 W. Scripts and assets add to this. Shipping precompiled bytecode would let you drop the parser (tens of KB), but the bytecode must then match the 32-bit build. |
| **RAM, interpreter** | about 10-20 KB after the standard libraries are opened | Plus the bytecode and data of your scripts. |
| **RAM, heap budget** | set it, for example 64 KB | The garbage collector can need headroom above the live data, so 64 KB holds perhaps 30-40 KB of live data. Total with the canvases in `multicore.md`: about 227 KB for canvases in half-res mode (150 KB in full-res mode, see [display-modes.md](display-modes.md)) plus 64 KB for Lua plus stacks, well under the 520 KB. |
| **CPU, plain script code** | roughly 5-15 million Lua VM instructions per second at 150 MHz, which is 20-100x slower than the same logic in C | At 30 fps with 10 ms for Lua, that is about 50,000-150,000 instructions per frame: plenty for game logic, hopeless for per-pixel loops. |
| **CPU, calling an engine function** | roughly 1-3 microseconds per call | A few hundred calls per frame is about 1 ms. |
| **CPU, garbage collector** | about 0.1-1 ms per frame if it runs in small steps | A single full collection can take several milliseconds, so don't let it run in one go. |
| **CPU, loading a script** | tens of milliseconds to compile a few hundred lines | Once at startup, and it also needs RAM while compiling. |

The numbers that matter most are the first CPU row and the garbage collector row. A game that stays inside those numbers has no problem. Core 1 (display, input, audio) is not affected, because Lua only runs on core 0.

## 5 - The Lua API (first draft)

All numbers are integers unless stated. Colours are RGB565 ints, same as the C canvas. Names mirror `canvas.h` so the C and Python sides are easy to keep in step.

```lua
-- canvas
canvas.fill_rect(x, y, w, h, color)
canvas.rect_outline(x, y, w, h, color)
canvas.text(x, y, str, scale, fg, bg, font)   -- bg = nil for transparent. font is "5x7" (the default),
                                              -- "8", "16", "20" or "24" (monospaced, the number is the height in
                                              -- pixels), or "inter16" or "inter24" (proportional, scale is ignored)
canvas.text_size(str, font, scale)      -- width and height of a string in pixels, for any font
canvas.font_size(font)                  -- returns the width of one character and the height, in pixels.
                                        -- Fonts are monospaced, so a string is #str * width wide
canvas.blit(sprite, x, y)               -- honours the colour key
canvas.draw_sprite(sprite, x, y, overlay)                 -- overlay false replaces, true keeps what is under key pixels
canvas.draw_sprite_scaled(sprite, x, y, w, h, overlay)    -- nearest-neighbour stretch to w x h
canvas.draw_sprite_tinted(sprite, x, y, color)             -- the sprite's shape in one colour, for icons
canvas.set_pixel(x, y, color)   canvas.hline(x, y, len, color)   canvas.vline(x, y, len, color)
canvas.line(x0, y0, x1, y1, color)
canvas.circle(cx, cy, r, color)   canvas.fill_circle(cx, cy, r, color)
canvas.round_rect(x, y, w, h, r, color)   canvas.fill_round_rect(x, y, w, h, r, color)
canvas.round_corners(x, y, w, h, r, color)  -- paints only the corner pieces, to round a drawn image
canvas.width, canvas.height             -- 160x120 or 320x240, per the app's resolution
-- colour helper
rgb565(r, g, b)
-- assets
local sprite = assets.load("cup_0deg")  -- reads the PPF1 .bin built by the scripts
-- input (see input-library.md for behaviour)
input.pressed(BTN.A)   input.down(BTN.A)   input.released(BTN.A)
input.held(BTN.A)      input.hold_started(BTN.A)
input.joy_x()          input.joy_y()
-- time and audio
time.ms()              audio.play(sound)
-- saving (atomic: temporary file, check, rename)
storage.save(name, text)    storage.load(name)
```

A game is a script that defines three functions the engine calls:

```lua
function init() end        -- once, after the engine has set up
function update(dt) end    -- once per frame, dt in milliseconds
function draw() end        -- after update, then the engine presents the canvas
```

Display mode and the global menu (see [display-modes.md](display-modes.md)): an app sets a global `resolution = "half"` (the default) or `"full"` before `init()` runs. The Menu button belongs to the engine and never reaches the app, so `BTN.MENU` is not exposed. An app may define an optional `quit()`, called before it is closed from the global menu, so it can save. In full mode, `draw()` must repaint the whole screen every call. Typing text is done by the engine, not the script: `system.text_entry{...}` pauses the app, shows the keyboard (full screen for any app, or a bottom-half popup for full mode apps) and returns the text to an optional `on_text(text)`. The keyboard code lives in the menu's Lua state, not the app's.

Two things support the soft power switch (see the spec, section 2.3). The engine calls an optional `suspend()` in the script just before the device goes to standby, so a game can stop what it is doing. And saving goes through `storage.save`, which writes atomically, so a script can't leave a half-written save. Scripts never write files directly (the `io` library is not opened).

`doc/` gets a short reference for this API, and an annotated stub file (`api.lua`, using lua-language-server comments) gives completion and type checks in VS Code. It is the single place where a function's name, arguments and behaviour are written down. The C bindings and the Python bindings both follow it.

## 6 - Desktop testing with Lupa

- **How:** `pip install lupa` (add it to the `simulator` group in `pyproject.toml`). A runner creates a `LuaRuntime` (the Lua 5.4 module), registers the Python engine functions as the `canvas`, `input`, `assets`, `time` and `audio` tables, loads the game script, and drives `init`, `update` and `draw` from the pygame loop.
- **`picodisplay.py` stays**, now as the backend behind `canvas.*`. A new `picoinput.py` provides `input.*`, with the keyboard as its raw source. `Display.poll()`, `show()` and the window code are unchanged.
- **Hot reload:** reload the script when its file changes, keeping the window open. Applies to every Lua file, including the built-in launcher, quick menu and settings ([../spec/main-menu.md](../spec/main-menu.md), section 8).
- **One way to develop UI:** menus and apps are designed as Lua against this runner, not in HTML or a browser. A browser host (Lua compiled to WASM) was considered and rejected: it would be a second implementation of the engine API to keep in step, and the DOM and CSS do not exist on the device. The runner is the only desktop host unless the C/SDL2 fallback in section 7 is taken.
- **Hardware is not simulated.** The Wi-Fi radio, DHCP, the web server, the SD card driver, the backlight, the amplifier, the soft power switch, the watchdog and the second core have no simulator version, and none is planned. A feature that needs one is tested in two other ways: its logic is written apart from the hardware and tested on a laptop in C, and the rest is checked on the board.
  What the simulator does need is the **Lua side** of that hardware, so menus and apps can be written and looked at on a laptop. For each such feature it provides a small **stand-in**: the same engine calls as the firmware, returning plausible answers, with keys or a script standing in for real events (a phone joining, a download finishing, a card being full). A stand-in is not a copy of the device's code and does not try to behave exactly like it. It is allowed to be wrong in timing, in rare errors and in anything the Lua cannot see.
  Software that the Lua can see the result of **is** real in the simulator, for example the QR encoder and the settings and setup file parsers, because the screen depends on its output.
  Which stand-ins exist today is in [../tasks.md](../tasks.md) (Simulator).
- **What it can't tell you:** speed (the laptop is far faster than a 150 MHz core) and memory (no heap limit). Add a per-frame count of API calls to the simulator's title bar as a rough warning, and do real timing on the Pico.
- **Number differences:** firmware integers are 32 bits and its floats are single precision. Lupa's Lua uses 64 bits. Game code must not rely on large integers, overflow wrap-around or double precision. A lint rule or a note in the API reference covers it.

## 7 - Keeping the C and Python sides in step

This is the old mirror problem again, but only for the thin API surface, not whole games.

1. The API reference and `api.lua` are the source of truth.
2. **Conformance scripts**, in `tests/lua/`: small Lua scenes (a fill, a clipped rectangle, text, a keyed sprite, a joystick sequence) that end by printing a checksum of the canvas. Run them in the simulator, then on the Pico over USB serial, and compare the numbers.
3. Input behaviour is covered by the vector tests already planned in `input-library.md`.
4. If the mirror becomes a burden, the fallback is a desktop host written in C (SDL2) that compiles the real `canvas.c` and `input.c` and embeds the same Lua. That removes the Python mirror entirely, at the cost of replacing pygame.

## 8 - The spike (go / no-go)

Run before changing any other document. About a day.

1. Build Lua 5.4 with `LUA_32BITS` into the firmware.
2. Bind `canvas.fill_rect`, `canvas.text`, and a keyed sprite blit.
3. Write the benchmark from `main.c` as a Lua script, in both display modes (half-res double-buffered at 160x120, and full-res single-buffered at 320x240, see [display-modes.md](display-modes.md)): 24 moving sprites, a background (as a single C call), the FPS text.
4. Record: frame time and the share spent in Lua, the longest frame (garbage collector pauses), flash used, RAM used (heap plus Lua state).

Proposed pass criteria, adjust as you like:

| Measure | Pass |
| --- | --- |
| Lua time per frame | under 30% of the frame budget (about 10 ms at 30 fps) |
| Longest frame | under 1.5x the average |
| Flash for the interpreter | under 300 KB |
| Lua heap | fits the budget in section 4 with room to spare |

If it fails, the fallback is games in C, with the simulator as it is today.

### Status

Built, not yet run on the board. `lua_spike_run()` in `main.c` runs `src/spike/bench.lua` for 10 seconds at half-res and then 10 seconds at full-res before the old C test starts, and prints lines starting with `spike` over USB serial: fps, frame time, time in `frame()` (this includes the C drawing it calls, so the Lua-only share is smaller), the longest `frame()` call (garbage collector pauses show up here), and the Lua heap (after the libraries, after the script, now, peak) against a 64 KB cap. Remove the call from `main.c` when the numbers are in.

Measured so far, from the build: flash 51.7 KB before and 244.4 KB after, so Lua plus the bindings cost about 193 KB. Static RAM went from 199 KB to 217 KB, almost all of it the 16 KB core 1 stack. The libraries opened are base, table, string and math.

Two deviations from the plan: the script is embedded in the firmware at build time (CMake turns `bench.lua` into a C array), and it runs on core 1, because core 0's 2 KB stack is too small for Lua (see tasks.md).

## 9 - Phases

1. **Spike** (section 8). Decide.
2. **API and desktop runner.** Write the API reference and `api.lua`. Build the Lupa runner around the existing `picodisplay.py`. Port `simulator/example_app.py` to Lua.
3. **Engine bindings in C.** `PicoFirmware/src/interface/lua_bindings.c` registers the API. `main.c` becomes a launcher that runs a script.
4. **Conformance scripts** and the checksum comparison.
5. **Input and audio bindings**, as those libraries land.
6. **Load scripts and assets from the SD card.** Needs a FAT driver and the SPI sharing rules in `multicore.md`.

## 10 - Risks

| Risk | Mitigation |
| --- | --- |
| Lua too slow for a game | Move the hot path into C functions. The spike measures this before anything else is built. |
| Garbage collector hitches | Incremental mode, small steps each frame, reuse tables. Measure in the spike. |
| Lua and C (or Python) APIs drift | Single API reference, conformance scripts, a fallback to a C desktop host |
| Harder to debug on the device | Develop on the desktop first, send script errors over USB serial with the file and line |
| Number-type differences between Lupa and the firmware | Keep game math inside 32 bits and single precision. Test on the device. |
| No SD or file access yet | Embed scripts in flash first, SD later |

## 11 - Changes to other files

### Already made, in `doc/`

These now describe the Lua direction. If the spike fails, they need reverting.

| File | What changed |
| --- | --- |
| `Specification and Design.md` | Sections 4.1 (language and SDK), 4.2 (program structure) and 4.3 (debug and test) are written, marked "planned". Section 2.2 says games call the input interface through Lua, and that the simulator runs the same Lua scripts. |
| `plans/input-library.md` | Architecture diagram has a Lua layer. Section 2 lists the Lua names (`input.pressed(BTN.A)` and so on). Section 4 adds `lua_input.c` and `simulator/luahost.py`. The Python mirror stays. |
| `plans/input-library-tasks.md` | T0 also fixes the Lua names. New task T7 (Lua bindings, C and Python, plus the demo ported to Lua). T6 builds the Lua sources. |
| `plans/multicore.md` | Game logic is Lua on core 0 with one `lua_State`. New hazard row for the Lua state and heap. Simulator is pygame plus Lupa. Phase 0 measures Lua time separately. Phase 5 (parallel rendering) becomes a C-side feature. Decision 3 leans to scripts and assets on the SD card. |
| `README.md` | Index lists this plan. |

### Still to do, outside `doc/`

Only after the spike passes.

| File | Change |
| --- | --- |
| `README.md` (repository root) | Goals line "Written in C using the Raspberry Pi Pico SDK": say C engine plus Lua games. Repository structure: describe `simulator/` as the Lupa runner, and add the `apps/` and `scripts/` folders, which aren't listed. Environment setup: add installing Lua tooling (`brew install lua`, `lupa`). |
| `simulator/README.md` | Describe the Lupa runner and Lua example. Drop the `requirements.txt` line (the project uses `pyproject.toml`). |
| `simulator/example_app.py` | Replace with `example_app.lua` and a small Python runner. |
| `pyproject.toml` | Add `lupa` to the `simulator` dependency group. |
| `PicoFirmware/CMakeLists.txt` and `src/` | Add `lib/lua/` and `src/interface/lua_bindings.c`, define `LUA_32BITS`, link the new sources. |
| `scripts/` | No change. The Python scripts stay. |
