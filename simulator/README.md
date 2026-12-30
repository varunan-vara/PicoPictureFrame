# simulator

Runs app drawing code on your computer with pygame, so you can try it without flashing the Pico.

`picodisplay.py` mocks the firmware's canvas and display:

- `Display(width)` is a canvas of 160x120 (half res) or 320x240 (full res), the same two sizes `display_blit()` accepts
- `fill_rect`, `rect_outline` and `text` take the same arguments as the functions in `canvas.h`
- Colours are RGB565 ints made with `rgb565(r, g, b)`, and are shown with the precision the panel has
- `text` uses Font5x7 by default, or Font8, Font16, Font20 or Font24 with `font="8"` and so on. All are read straight from the firmware's `PicoFirmware/src/display/font/` files
- `show()` is the stand-in for `display_blit()`. It scales the canvas to the window, and adds black bars when the window isn't 4:3

The window opens at 502x376 (about a 2.8" screen) and can be resized.

## Running

```
pip install -r requirements.txt
python3 example_app.py
```

Write an app the way `example_app.py` does: build a `Display`, draw each frame, call `show()`, and loop while `poll()` returns `True`.

## Running the launcher (Lua)

```
python3 simulator/luahost.py
```

`luahost.py` runs `PicoFirmware/src/launcher/launcher.lua` through Lupa (Lua 5.4, the version the firmware uses). It provides the `canvas`, `input`, `touch`, `system` and `time` tables and `rgb565`, and loads themes with `require`. Arrow keys are the stick (both the direction buttons and `input.joy_x()` / `input.joy_y()`, which read +/-1.0 with no in-between values), Z or Enter is A, X is B, W connects or disconnects Wi-Fi (it starts disconnected, and `system.wifi()` follows it), the mouse is the touchscreen (click to tap, drag to swipe). `time.clock()` is this computer's local time.

`canvas` calls check their arguments like the board's binding will: a coordinate must be a whole number, so `canvas.fill_rect(0.5, ...)` is an error here as well.

To try it without a window, give it scripted input and save the last frame:

```
python3 simulator/luahost.py --script "5:left 20:down 30:right" --frames 60 --shot out.png
```

Actions are `left right up down a b`, `tap=x,y`, `swipe=x0,y0,x1,y1`, `wifi=1` or `wifi=0`, `clock=H,M` and `noclock` (shows `--:--`), each as `frame:action`.

Not done yet: starting an app (`system.launch` reports a failure), reloading on save, and the real input and touch libraries (the keyboard and mouse classes in `luahost.py` are small stand-ins).
