# Plan: display modes and the global menu

Status: proposal. Nothing here is implemented. Frame times marked "estimate" are worked out from the measured numbers below and need checking on the board.

## 1 - The two modes

An app picks one of two display modes when it starts. The main menu always runs at full resolution.

| | **Half-res, buffered** (mode H) | **Full-res, single buffer** (mode F) |
| --- | --- | --- |
| Canvas | 160x120, doubled to 320x240 by `display_blit()` (scale 2) | 320x240 (scale 1) |
| Buffers | Two, swapped every frame (double buffered) | One. There is no back buffer |
| Canvas RAM | 77 KB (2 x 38.4 KB), plus a 150 KB menu canvas = 227 KB | 150 KB, shared with the menu |
| Draw cost | About 1.5 ms per frame (measured on the benchmark) | About 6 ms for the same scene (estimate, 4x the pixels) |
| Frame time | About 40 ms, set by the blit (measured: 40.4 ms) | About 45 ms, draw plus blit (estimate) |
| Frame rate | About 25 fps | About 22 fps (estimate) |
| Art and asset size | 4x smaller (a full-screen background is 38 KB) | 4x larger (150 KB) |
| Good for | Pixel art, fast drawing, small assets | Sharp text, fine detail |
| Screen survives the global menu? | Yes, the last frame stays in memory | No, the game repaints it on resume |

**Reading of "no buffer".** I took it to mean no second (back) buffer: mode F has a single full-res canvas that is drawn into, then sent. The other reading is no framebuffer at all, drawing straight to the panel. That is described in section 9 and not chosen.

Both modes are limited by the same SPI link. The panel is sent all 320x240 pixels in either mode: measured 38.9 ms for a full-res blit, which is about 25 fps at most. Full-res costs more in drawing time and in RAM, not in transfer time.

## 2 - Memory

The engine keeps one static pool sized for the larger of the two modes, 227 KB, and divides it up when an app starts:

| Mode | Pool use |
| --- | --- |
| Main menu, and mode F apps | One 150 KB canvas |
| Mode H apps | Two 38.4 KB game canvases and one 150 KB menu canvas (for the global menu) |

That leaves about 293 KB of the 520 KB for the Lua heap (64 KB budget), the core stacks, the SDK and `linebuf` (2.5 KB). The pool is not freed between apps. It is re-divided, so switching modes never fragments memory.

## 3 - Frame loop

Core 1 owns the display hardware in both modes (see `multicore.md`). Core 0 calls the app's `update(dt)` and `draw()`.

**Mode H** (as in `multicore.md`, section 5): core 0 draws into the back canvas, hands it to core 1 with `present()`, swaps, and starts the next frame while core 1 sends the old one. Drawing and sending overlap, so the frame time is the slower of the two, the blit.

**Mode F**: with one canvas, `draw()` cannot run while the canvas is being sent. `update()` doesn't touch the canvas, so it can.

```
core 0                               core 1
update(N+1)                          blit frame N  (about 39 ms)
wait for the blit to finish   <----  done
draw frame N+1 into the canvas
present() ------------------------>  blit frame N+1
update(N+2)                          ...
```

The frame time is roughly draw plus blit. The order the app sees is unchanged (update, then draw, every frame). Only the timing shifts.

## 4 - The global menu

The Menu button (GP4) opens the same menu from anywhere, in either mode.

**Owned by the engine.** The Menu button is read by the engine before the app's `update()` runs. The app never sees it (`BTN.MENU` is not exposed to Lua). The press is latched by the input sampler on core 1 (see `multicore.md`), so it isn't missed during a long frame or a load. Core 0 acts on it at the next safe point:
- between frames, or
- from a Lua instruction-count hook (`lua_sethook`) that checks the latched flag every few thousand instructions, so even a script stuck in a loop can be interrupted. The hook raises an error to unwind out of the script, and the engine regains control. Engine functions written in C, such as `storage.save`, run to completion first, so an atomic save is never cut in half.

**Entries.** Resume, and Main menu, which closes the running app and returns to the launcher. That is the "quit app" action.

**While the menu is open**
- `update()` and `draw()` are not called, and audio is paused.
- The game clock is stopped. `time.ms()` excludes the paused time, so the first `update(dt)` after resume doesn't get a huge `dt`.
- Input goes to the menu. When it closes, the press that closed it is consumed, and the game sees no new edges until those buttons are released.

**Mode H**
1. The last presented frame stays intact in the game canvases, because core 0 has stopped drawing.
2. The menu draws into the 150 KB menu canvas. It can start from a 2x-upscaled, dimmed copy of the last frame, which gives a dimmed backdrop for free, and is sent at scale 1.
3. Resume sends the saved frame again at scale 2 and carries on. No redraw by the app is needed.

**Mode F**
1. The menu is full-res too, so it draws into the same single canvas and overwrites the game's frame.
2. Resume calls `draw()` once to repaint the screen, then carries on.
3. **Rule for mode F apps:** `draw()` repaints the entire screen from the app's state every call, and never assumes pixels from an earlier frame are still there. The benchmark already works this way. An app that must keep a picture between frames (a drawing app, for example) should use mode H, or hold its own copy in RAM.

**Switching away (quit, or launching another app)**
There are no background apps: one app runs at a time, and leaving it always ends it. Every way out goes through the same steps, so an app can always save first:
1. The engine calls the app's optional `quit()`, so it can save with `storage.save`. `quit()` runs under the same instruction-count hook with its own time limit (a few hundred milliseconds, to tune), so it cannot hold the device up.
2. It closes the Lua state, which frees the heap, and stops all audio.
3. It re-divides the pool for the next app (the launcher is mode F) and starts it.

**The Menu button wins over a bad app.** The app never sees the button and cannot block it, in three layers:
1. Between frames, core 0 checks the latched press.
2. In the middle of a script, the instruction-count hook checks it every few thousand instructions and unwinds out of the script.
3. If the app is stuck inside a C engine call (a stalled SD write, for example) the hook never runs, so the hardware watchdog is the last resort: the engine feeds it every frame and it reboots to the launcher if a frame never finishes.

If an app hangs or crashes, `quit()` is skipped, so a save that wasn't already made is lost. An atomic `storage.save` leaves the previous save intact. Apps that matter should save at natural checkpoints (a level finished, a score set), not only in `quit()`.

**Where the menu code lives.** The menu is Lua, like the launcher (rule in `lua.md`, section 1: C is only for low-level hardware interaction). The C engine only latches the Menu button, pauses the app and hands control to the menu script. The overlay has to run while the app's Lua state is suspended, so it can't be part of that state: it runs in its own small Lua state with its own heap budget, separate from the app's. The menu's draw and input calls use the same API as games.

## 5 - What an app declares

An app sets a global before `init()` runs, which the engine reads when it launches the app:

```lua
resolution = "half"   -- or "full". Default: "half"
```

- `canvas.width` and `canvas.height` are 160x120 or 320x240 to match. Scripts must not hard-code the size.
- Optional `quit()` hook, called before the app is closed from the global menu (section 4).
- In mode F, `draw()` repaints everything (section 4).

## 6 - Assets and touch

- **Art is made per mode.** `scripts/resize_png_to_screen.py` defaults to 160x120, and `--size 320x240` gives full-res art. The PPF1 format already stores each image's own width and height. A half-res sprite shown in a mode F app would need an optional 2x scaled blit in the engine.
- **`build_assets.py`** will need to know each app's mode, for example from the resolution it declares.
- **Storage:** full-res art is 4x larger, which is fine for 4 MB of flash and the SD card, but loads from the SD card take longer.
- **Touch:** the touch controller reports panel coordinates (320x240). In mode H the engine divides them by 2 so apps see canvas coordinates.

## 7 - Simulator

The pygame simulator already supports both sizes (`Display(width=160)` and `Display(width=320)`). It has no real buffering difference, so one extra rule makes it catch mode F mistakes: when the menu opens in a mode F app, the simulator fills the canvas with a garbage colour. A game that relied on the old pixels being there then shows the problem on the laptop, not only on the board.

## 8 - Phases

Each phase ends with a measurement.

0. **Baseline.** Record the full-res blit and draw times, and the real SPI baud rate (see `multicore.md`, phase 0). Check the mode F frame time estimate against the board.
1. **Pool and mode selection.** One static pool, divided per mode when an app launches. Check: switching between apps of both modes leaves the free RAM unchanged.
2. **Mode F present path.** Single canvas with `update()` overlapping the blit. Check: frame time is about draw plus blit, and nothing tears or glitches.
3. **Global menu.** The engine-owned Menu button, pause and resume in both modes, the quit flow, and the instruction-count hook. Check: the menu opens from a script stuck in an infinite loop, and resume looks identical in both modes.
4. **Assets and touch** per mode (section 6).
5. **Simulator** support, including the mode F canvas wipe.

## 9 - Open decisions

1. **"No buffer" reading.** I chose single buffer. The alternative is no framebuffer at all, drawing straight to the panel with a window set for each draw call. That needs almost no RAM, but it can't read pixels back, so transparency and overlays would have to be redrawn from the app's own state. Every draw call is a separate SPI transaction with a few setup bytes, which is slow for many small draws, and flicker and tearing are likelier. It suits a plain UI, not a game with a scrolling background. If that is what you meant, section 3 and the mode table change.
2. **Menu entries.** Is Resume plus Main menu (quit) enough, or do you want Restart app as a separate entry?
3. **Default mode** when an app doesn't declare one. I proposed half.
4. **Forced quit.** Section 4 now guarantees the overlay opens (hook, then watchdog). Still open: whether holding Menu for a couple of seconds should also skip the overlay and quit straight to the launcher, using the hold mode from `input-library.md`.
