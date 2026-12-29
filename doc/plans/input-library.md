# Plan: input library (buttons and joystick)

Status: the C library is built, using the defaults in section 5. Not yet tried on the board. The Python mirror and the Lua binding are not built.

How to divide the work between people or agents is in [input-library-tasks.md](input-library-tasks.md).

Pins and the behaviour each input needs (press, down, hold, analog, digital) are in `Specification and Design.md`, sections 2.2 and 3.1. This file covers how to build the library.

## 1 - Architecture

Three layers, so the tricky logic is the same in Python and C and only the bottom layer differs.

```
game code      Lua: input.pressed(BTN.A), input.joy_x(), ...   (via a thin binding)
   |
C API          input_pressed(BTN_A), input_joy_x(), ...
   |
logic layer    debounce, edge detect, dead zone, scaling, hysteresis
   |
raw source     Pico: GPIO + ADC            Simulator: pygame keyboard
```

The logic layer takes a plain struct of raw readings and never touches hardware, so it runs on a laptop for tests:

```c
typedef struct {
    uint8_t  buttons;   // bit per physical button, 1 = down (already inverted from active-low).
                        // Bit 4 is the power switch (1 = on): the logic layer masks it out
    uint16_t adc_x;     // 12 bit
    uint16_t adc_y;
    uint32_t ms;        // timestamp, for the debounce lockout and the hold timer
} input_raw_t;
```

## 2 - API (the contract)

```c
typedef enum { BTN_A, BTN_B, BTN_MENU, BTN_JOY_SW,
               BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_COUNT } button_t;

void  input_init(void);           // sets up pins, calibrates the stick centre
void  input_reset(uint16_t center_x, uint16_t center_y);  // logic layer only, clears all state
void  input_update(void);         // once per frame: sample, then step the logic
void  input_step(const input_raw_t *raw);   // logic layer only, used by tests and input_update()
bool  input_pressed(button_t b);  // true only on the frame it went down
bool  input_down(button_t b);     // true every frame while down
bool  input_released(button_t b); // true only on the frame it went up
bool  input_held(button_t b);     // true every frame once down for INPUT_HOLD_MS or more, until released
bool  input_hold_started(button_t b); // true only on the frame input_held() became true
float input_joy_x(void);          // -1.0 .. 1.0
float input_joy_y(void);
```

The Python mirror (`simulator/picoinput.py`) uses the same names and behaviour.

Games are written in Lua (see [lua.md](lua.md)) and see the same contract through a thin binding:

```lua
input.pressed(BTN.A)   input.down(BTN.A)   input.released(BTN.A)
input.held(BTN.A)      input.hold_started(BTN.A)
input.joy_x()          input.joy_y()
-- BTN.A  BTN.B  BTN.JOY_SW  BTN.UP  BTN.DOWN  BTN.LEFT  BTN.RIGHT
```

`BTN_MENU` stays in the C enum because the engine reads it, but the Lua binding does not expose it. The Menu button is reserved for the global menu ([display-modes.md](display-modes.md), section 4). On the Pico the binding is C (`lua_input.c`) wrapping the functions above. In the simulator, the Python mirror is registered into Lupa as the `input` table. The Python mirror therefore stays, unless the C desktop host fallback in lua.md (section 7) is chosen.

The joystick's analog and digital modes are not a setting. A game uses `input_joy_x/y` for analog, or `BTN_UP/DOWN/LEFT/RIGHT` for digital. Both are always available.

## 3 - Logic rules

- **Buttons:** active-low with pull-ups, so invert first. Debounce with a lockout: accept the first edge immediately, then ignore changes for about 10-20 ms. This adds no press latency.
- **Press, down and release:** keep the previous and current state. `pressed = now && !prev`, `released = !now && prev`, `down = now`. Pressed and released last exactly one `input_update()`.
- **Hold:** a second mode on every button and every digital direction, for long pushes. The game can read it alongside press and down. The earlier draft called the level signal `held`. It is now `down`, and `held` means the delayed signal below.
  - When an input first goes down, the library records `ms` as the start time.
  - A push shorter than `INPUT_HOLD_MS` gives `pressed` at once, and `held` never becomes true.
  - A longer push gives `pressed` at once as before. When `ms - start` reaches `INPUT_HOLD_MS` and the input is still down, `held` becomes true, `hold_started` is true for that one update, and `held` stays true until release.
  - Start time and a "hold already fired" flag are kept per input in the logic layer's state, not in `input_raw_t`. Only the `ms` timestamp comes from the raw struct.
  - Timing resolution is the update rate, about 33 ms at 30 fps, or 1 ms if the input is sampled at 1 kHz on core 1 (see `multicore.md`).
  - `INPUT_HOLD_MS` starts at 500 and is tuned on the real buttons.
- **Joystick axes:**
  1. Oversample the ADC (4-8 reads, averaged).
  2. Calibrate the centre at `input_init()` by averaging samples (stick untouched at boot).
  3. Scale each side of the centre separately, then clamp to +/-1.
  4. Apply a dead zone (start at 0.1) and rescale so the output still reaches 1.0.
  5. Per-axis invert and swap flags for mounting orientation.
- **Digital directions:** on above 0.5, off below 0.3, checked per axis so a diagonal gives two directions. The result goes through the same press, down, release and hold state machine as the buttons. For a direction, the hold time counts from when it turned on, and starts again if it turns off (below 0.3) and back on.
- **Simulator source:** arrows or WASD for the stick (+/-1.0, optionally smoothed), Z and X for A and B, Esc for Menu, Enter for the stick switch. Read with `pygame.key.get_pressed()` inside `update()`, after `Display.poll()` has pumped events.

## 4 - Files

| File | Purpose |
| --- | --- |
| `PicoFirmware/include/input/input.h` | The contract |
| `PicoFirmware/src/input/input.c` | Logic layer, no hardware calls |
| `PicoFirmware/src/input/input_hw.c` | GPIO and ADC reads for GP2, GP3, GP4, GP14, GP26, GP27 |
| `simulator/picoinput.py` | Python mirror with keyboard source |
| `PicoFirmware/src/interface/lua_input.c` | Lua binding for the `input` table (firmware) |
| `simulator/luahost.py` | Lua runner from lua.md, registers `picoinput` as the `input` table |
| `simulator/tests/` | Python logic tests |
| `tests/input_vectors/` | Shared sample streams and expected outputs (CSV), used by both the Python and C tests |
| `PicoFirmware/tests/` | Host build of `input.c` that replays the vectors |
| `doc/Specification and Design.md` | API table added next to the existing input section |

## 5 - Open decisions

Defaults are in bold. Work on the contract can start with them and change cheaply before step T0 is closed.

1. **Y-axis sign:** **up = +1.0** (the `BTN_UP` digital input is the unambiguous alternative), or up = -1.0 to match screen coordinates.
2. **Update rate:** **`input_update()` once per game frame (30 fps)**. A tap shorter than one frame can be missed. Latching edges in a GPIO interrupt is the later fix if that matters.
3. **GP6 switch:** **not part of this library.** It is the soft power switch (spec section 2.3), read by the power code and never exposed to games as a button.
4. **Hold time:** **`INPUT_HOLD_MS` = 500 ms**, one value shared by every button and direction, tuned on the real hardware.
