# Plan: touchscreen input (taps, swipes, queued gestures)

Status: logic layer, queue, hardware driver and vectors are written (section 8) using the defaults in section 7. The driver has not run on the board. Not done: banded blit, Lua binding, simulator mouse source, calibration. The state is read by one thread only; the seqlock in section 4 comes with the core 1 sampler. `touch_raw()` was added so an app can read the raw sample.

This is the touch half of the input library. It follows the same layering and naming as [input-library.md](input-library.md), and its contract lives in the same header, `PicoFirmware/include/input/input.h`.

The touch controller is the XPT2046 on `spi1`, with its pen interrupt on GP17 (TP_CS = GP16). Pins are in `Specification and Design.md`, section 3.1. It is a resistive panel, so it needs pressure filtering, debouncing and calibration that the buttons don't.

## 1 - The problem to solve

A finger tap lasts about 60-150 ms. Games run at about 30 fps (33 ms per frame), and a frame can take much longer than that during a scene change or a save. Reading the touch screen once per frame and keeping only "is it down right now" loses touches in two ways:

1. **Missed touch.** A tap that starts and ends between two reads is never seen.
2. **Overwritten touch.** Two taps arrive while the game is busy with the first. The game sees only the newest, or only the fact that "something happened".

So there are two separate jobs:

- **Sample fast and independently of the game's frame time**, so a touch is always seen.
- **Keep finished gestures in a queue**, so the game gets every one of them, in order, when it is ready.

## 2 - Architecture

```
game code      Lua: touch.down(), touch.x(), touch.poll() ...      (via a thin binding)
   |
C API          touch_update() + touch_state()      touch_poll() + touch_flush()
   |                (snapshot, one per frame)            (queue, one per gesture)
   |
logic layer    debounce, pressure gate, edge latches, dx/dy, gesture classifier   <- touch_step()
   |
raw source     Pico: XPT2046 over spi1 + TP_IRQ     Simulator: pygame mouse
```

The logic layer takes one raw sample and never touches hardware, so it runs on a laptop for tests, like `input_step()`:

```c
typedef struct {
    bool     contact;   // finger on the glass: pressure above TOUCH_PRESSURE_MIN
    uint16_t raw_x;     // XPT2046 12 bit (0..4095), median of a few reads
    uint16_t raw_y;
    uint16_t pressure;  // derived from Z1/Z2, 0 when there is no contact
    uint32_t ms;        // timestamp of the sample, used for hold time and gesture timing
} touch_raw_t;
```

Two mechanisms side by side. A game uses either or both:

| Mechanism | Answers | Never loses |
| --- | --- | --- |
| **State snapshot** (`touch_state_t`) | Where is the finger now, is it down, did it go down or up since my last frame | A press or release, even if the whole tap fit between two frames |
| **Gesture queue** (`touch_event_t`) | What taps and swipes finished, in order | A gesture, until the queue is full (section 4) |

## 3 - API (the contract)

All of this goes in `input.h`, next to the button API.

```c
typedef enum {
    TOUCH_GESTURE_NONE = 0,
    TOUCH_GESTURE_TAP,
    TOUCH_GESTURE_LONG_PRESS,   // optional, see section 7. Fires while the finger is still down
    TOUCH_GESTURE_SWIPE_LEFT,
    TOUCH_GESTURE_SWIPE_RIGHT,
    TOUCH_GESTURE_SWIPE_UP,
    TOUCH_GESTURE_SWIPE_DOWN
} touch_gesture_t;

// What the game reads every frame. Coordinates are screen pixels, 0..319 and 0..239.
typedef struct {
    bool down;              // finger on the glass (debounced)
    bool pressed;           // went down since the last touch_update(). Can be true together with released
    bool released;          // went up since the last touch_update()

    int16_t x, y;           // position now. While not down: where the last touch ended
    int16_t dx, dy;         // movement since the last touch_update(), summed over every sample
    int16_t start_x;        // where the current (or last) touch began
    int16_t start_y;
    uint32_t hold_ms;       // how long the current touch has been down, 0 when up

    touch_gesture_t gesture; // newest gesture that finished since the last touch_update(), or NONE.
                             // A peek only. To see every gesture, use touch_poll()
} touch_state_t;

// One finished gesture, as stored in the queue.
typedef struct {
    touch_gesture_t gesture;
    int16_t  x, y;          // where it ended (for a tap: where it landed)
    int16_t  start_x, start_y;
    uint16_t duration_ms;   // finger down to finger up
    uint32_t ms;            // when it finished, so the game can tell how old it is
} touch_event_t;

void  touch_init(void);                          // sets up the controller, loads calibration
void  touch_update(void);                        // once per frame: snapshot the live state
void  touch_step(const touch_raw_t *raw);        // logic layer only. Called per sample by the sampler and by tests
const touch_state_t *touch_state(void);          // the snapshot from the last touch_update()

bool  touch_poll(touch_event_t *ev);             // oldest queued gesture, false if the queue is empty
void  touch_flush(void);                         // throw the queue away (after a scene change)
uint16_t touch_dropped(void);                    // gestures lost to a full queue since boot (debug)
```

What changed from the first sketch, and why:

- **`raw_x`, `raw_y` and `pressure` are not in `touch_state_t`.** Games should not use them, and the struct is copied every frame. They live in `touch_raw_t` for the logic layer, and the debug print shows them.
- **`pressed` and `released` can both be true in one snapshot.** That is how a short tap that fits between two frames is still reported. `down` is false then, and `gesture` is `TAP`.
- **`dx` and `dy` add up every sample**, not just the last two. A fast drag sampled at 100 Hz and shown at 30 fps still moves by the full distance.
- **`gesture` is a peek, `touch_poll()` is the full list.** Pick one style per game. If a game reads both, it handles the same tap twice.
- **A touch can be read without the queue**, the way the buttons are. The queue is for games that care about every tap.

Lua binding (the Lua binding is the only thing a game sees, see [lua.md](lua.md)):

```lua
touch.down()  touch.pressed()  touch.released()
touch.x()  touch.y()  touch.dx()  touch.dy()  touch.start_x()  touch.start_y()  touch.hold_ms()
touch.gesture()                          -- touch.TAP, touch.SWIPE_LEFT, ... or 0

local g, x, y, sx, sy, ms, age = touch.poll()   -- nothing returned when the queue is empty
touch.flush()
```

`touch.poll()` returns values, not a table, so a tap does not allocate and the garbage collector is not woken up by every touch.

Coordinates in Lua are in the game's canvas space, so a half-resolution game (160x120) gets 0..159 and 0..119 and never has to halve them. The C API stays in screen space. The global menu reads the C API (see section 7, decision 3).

## 4 - The queue

A ring buffer of `touch_event_t`, `TOUCH_QUEUE_DEPTH` = 16 slots (about 400 bytes).

- **One writer, one reader, no lock.** The sampler (core 1 once multicore lands, otherwise the main loop) is the only one that moves `head`. The game (core 0) is the only one that moves `tail`. Each reads the other's index. This matches the "one writer per piece of data" rule in [multicore.md](multicore.md).
- **When the queue is full, the new gesture is dropped** and `touch_dropped()` goes up. Dropping the oldest would need the sampler to move `tail`, which breaks the one-writer rule. 16 gestures at a human rate (a few per second) means a game would have to stall for several seconds to hit this.
- **Stale taps.** A game that is busy for 300 ms in a transition would see a tap from before the transition as soon as it polls. Two tools:
  - `touch_flush()` at the start of a scene, so nothing from the old scene leaks in.
  - `touch_poll()` skips events older than `TOUCH_EVENT_MAX_AGE_MS` (500, start value). `ev->ms` lets a game apply its own limit.
- **Only finished gestures go in the queue.** Down, move and up are not events. They are covered by the snapshot, which never loses an edge (next section).

### How the snapshot never loses an edge

`touch_update()` and the sampler would both write `pressed` and `released` if they were flags, so they are not flags. The sampler keeps counters that only it writes:

- `down_count` and `up_count` go up on each accepted press and release.
- `sum_dx` and `sum_dy` hold the running total of movement.
- A seqlock (a counter that is odd while the sampler is writing) guards the small live struct (`x`, `y`, `down`, start position, down time).

`touch_update()` copies the live struct (retrying if the counter changed), then compares the counts with the ones it saw last frame: `pressed = down_count != seen_down`, `released = up_count != seen_up`, `dx = sum_dx - seen_dx`. The snapshot owns its own copies, so there is still one writer per variable and no lock is needed. This also means that before multicore lands, the same code works with the sampler called from the main loop, and the seqlock never contends.

I considered pushing every raw sample through the ring and running the logic in `touch_update()`. It is simpler to test, but a full ring has to drop something, and dropping a "finger up" sample leaves the game thinking the finger is still down. Classifying at sample time and queuing only gestures avoids that failure.

## 5 - Logic rules

All numbers are starting values, tuned on the real panel.

- **Sampling:** every `TOUCH_SAMPLE_MS` = 10 ms. Read the pen interrupt pin (GP17) first. If it is high, nobody is touching, so skip the SPI read and report no contact. This keeps the shared bus free.
- **Reading:** the XPT2046 reports X, Y, Z1 and Z2. Take the median of 3 reads per axis (a resistive panel gives occasional wild values), and derive pressure from Z1 and Z2. Contact requires pressure above `TOUCH_PRESSURE_MIN`.
- **Debounce:** contact starts after 2 consecutive contact samples (about 20 ms) and ends after 2 consecutive no-contact samples. Without this, a bouncing finger splits one tap into two. The `ms` stamped on a press is the first of the two samples, so no time is lost.
- **Calibration:** raw 0..4095 to screen pixels with min and max per axis, plus swap and invert flags to match the landscape orientation (`LCD_MADCTL` in `display.c`). Clamp to 0..319 and 0..239. The constants are fixed in the first version. A 3-point calibration screen that saves to flash is a later step.
- **Tap:** finger up within `TOUCH_TAP_MAX_MS` = 300 of going down, and moved less than `TOUCH_TAP_SLOP_PX` = 12 from where it started.
- **Swipe:** finger up after moving at least `TOUCH_SWIPE_MIN_PX` = 40 within `TOUCH_SWIPE_MAX_MS` = 500. The direction is the axis with the larger movement. A slower or shorter move is a drag: no gesture, but `dx` and `dy` still report it.
- **Long press (optional):** the finger is still down after `TOUCH_HOLD_MS` = 600 and has not moved past the slop. Fires once, when the time is reached, not on release. The same touch then produces no tap on release.
- **Double tap:** not in the library. A game compares the `ms` of two `TAP` events.
- **Timing:** gesture duration and `hold_ms` use the sample timestamps, not the frame time, so a slow frame does not turn a tap into a long press.

## 6 - Hardware and the shared SPI bus

The touch controller shares `spi1` with the screen and the SD card (see `multicore.md`, section 6), and that decides how often it can be read.

- **Baud rate:** the screen runs at up to 50 MHz, the XPT2046 needs about 2 MHz. Each touch read switches the baud rate down with `spi_set_baudrate()` and back up afterwards, with the screen's chip select high. One read of 4 channels is a few hundred microseconds (estimate, measure).
- **The blit blocks the bus.** `display_blit()` holds the screen's chip select for the whole frame, about 39 ms at full resolution. No touch read can happen during that time. This is the real limit on how fast touches are sampled, not the game's frame rate.
- **Fix: send the frame in bands.** Split the blit into 4-8 bands of rows. Between bands the bus is released and the sampler takes a reading. That gives a sample every 5-10 ms even while a frame is being sent. The cost is a few extra window commands per frame.
- **The pen interrupt as a safety net.** GP17 goes low while the panel is touched. A GPIO interrupt on its falling edge can record "a touch happened at time t" without using the SPI bus. If a tap was shorter than the gap between reads, the game does not get a position, but the sampler knows to read at once and can report a tap at the last known position if the finger is still down. Without a position there is no event, so the bands remain the main fix.
- **Who reads:** whoever owns `spi1`. Today that is the main loop (call `touch_poll_hw()` between `display_blit()` calls and between bands). After the multicore work it is core 1, which already owns the display. Core 0 never touches the controller.

Typical human taps (60-150 ms) are much longer than the 40 ms frame, so at 25 fps nearly all taps are caught even without bands. The bands and the queue matter when the game stalls and when the panel is read less often.

## 7 - Open decisions

Defaults are in bold.

1. **Queue depth and age limit:** **16 slots, 500 ms**. Lower if stale taps feel wrong, higher for games that stall for long.
2. **Long press:** **include `TOUCH_GESTURE_LONG_PRESS`.** It mirrors the hold timer on the buttons. Drop it if no game wants it, and `TOUCH_GESTURE_NONE`/`TAP` stay unchanged.
3. **Coordinates in Lua:** **canvas space** (halved in half-resolution mode, as above). The alternative is always screen space, with a helper for games. The global menu and the keyboard overlay use screen space either way and see touches before the game ([display-modes.md](display-modes.md), section 4). The engine flushes the queue when an overlay opens and closes.
4. **Calibration:** **fixed constants first**, a calibration screen that saves to flash later. The alternative is a mandatory first-boot calibration.
5. **Banded blit:** **do it in the same phase as touch**, since a touch read cannot happen during a blit otherwise. The alternative is to accept one read per frame and rely on the queue alone.
6. **Stale-touch policy after a scene change:** **the game calls `touch_flush()`.** The engine could do it automatically on every `init()`. Decide with the first game that has transitions.

## 8 - Files

| File | Purpose |
| --- | --- |
| `PicoFirmware/include/input/input.h` | The contract: `touch_state_t`, `touch_event_t`, `touch_raw_t` and the functions above |
| `PicoFirmware/include/input/input_hw.h` | Add `touch_hw_init()` and `touch_hw_read(touch_raw_t *)` next to the button reads |
| `PicoFirmware/src/input/touch.c` | Logic layer and queue, no hardware calls |
| `PicoFirmware/src/input/touch_hw.c` | XPT2046 over `spi1`, pen interrupt, baud switching |
| `PicoFirmware/src/display/display.c` | Banded blit with a hook between bands (decision 5) |
| `simulator/picoinput.py` | Add a mouse source: button down = contact, window position mapped back through the letterbox to 320x240 |
| `PicoFirmware/src/interface/lua_input.c` | The `touch` table |
| `tests/touch_vectors/` | Shared sample streams and expected snapshots and events (CSV), used by the Python and C tests |

## 9 - Build order and checks

1. **Contract.** `input.h` types and function names, and the vector format. Check: the header compiles on its own.
2. **Logic layer, on a laptop.** `touch.c` and the vectors. Check these cases, each as a vector:
   - one tap, then a swipe in each direction
   - a tap that starts and ends between two `touch_update()` calls: `pressed` and `released` both true, `down` false, one `TAP` in the queue
   - two taps between two updates: two events in the queue, in order
   - a bouncing contact (down, up, down within 20 ms) gives one touch
   - 17 gestures with no polling: 16 queued, `touch_dropped()` is 1
   - an event older than the age limit is skipped by `touch_poll()`
3. **Simulator source.** Mouse into `touch_step()`. Check by eye: a demo draws a dot at the finger and logs gestures.
4. **Hardware read.** `touch_hw.c` with the debug print. Check on the board: raw X and Y span the panel, pressure is 0 when idle, the pen interrupt matches the contact.
5. **Calibration constants.** Check: the corners and the centre land within a few pixels.
6. **Banded blit.** Check: the picture is unchanged and the full-res blit time rises by less than a few ms (compare with the 38.9 ms measured in `display-modes.md`), and touch samples keep coming at about 10 ms during a blit.
7. **Lua binding.** Check: a script counts taps while it sleeps for 500 ms, and sees all of them afterwards.

## 10 - Risks

| Risk | Mitigation |
| --- | --- |
| Touch reads corrupt a blit or an SD transfer on the shared bus | One owner of `spi1` (section 6). Reads only between bands, with the screen's chip select high |
| Wrong baud rate left set after a touch read, so the screen is garbled | `touch_hw_read` always restores the display baud rate, and the init code asserts it in debug builds |
| Resistive noise gives phantom taps on a still screen | Pressure gate, median of 3, 2-sample debounce, and the slop distance on taps |
| A stalled game sees old taps and acts on them | Age limit and `touch_flush()` (section 4) |
| Half-resolution coordinates off by a factor of 2 | The Lua binding converts. A vector test covers both modes |
