#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include <stdint.h>

// One snapshot of the raw hardware inputs, as filled in by input_hw.c and read by the
// input logic layer (see doc/plans/input-library.md).
typedef struct {
    uint8_t  buttons;   // bit per physical button, 1 = down (already inverted from active-low).
                        // Bit layout is the INPUT_HW_* values in input_hw.h. Bit 4 is the power
                        // switch (1 = on): the logic layer masks it out
    uint16_t adc_x;     // joystick X, 12 bit (0..4095)
    uint16_t adc_y;     // joystick Y, 12 bit (0..4095)
    uint32_t ms;        // timestamp in milliseconds, for the debounce lockout and the hold timer
} input_raw_t;

// The first four are in the order of the raw button bits. The last four are the joystick
// read as digital directions
typedef enum {
    BTN_A, BTN_B, BTN_MENU, BTN_JOY_SW,
    BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT,
    BTN_COUNT
} button_t;

// Tuning numbers, to be confirmed on the real stick and buttons
#define INPUT_DEBOUNCE_MS 15
#define INPUT_HOLD_MS     500
#define INPUT_DEAD_ZONE   0.1f
#define INPUT_DIR_ON      0.5f
#define INPUT_DIR_OFF     0.3f
// Mounting orientation, so that right is +x and up is +y
#define INPUT_SWAP_XY     0
#define INPUT_INVERT_X    0
#define INPUT_INVERT_Y    0

// Hardware side (input_hw.c). input_init() sets up the pins and reads the stick centre, so
// leave the stick alone while it runs. input_update() samples once: call it every frame
void input_init(void);
void input_update(void);

// Logic layer (input.c), no hardware calls. input_reset() forgets all state and sets the raw
// ADC values of the resting stick; input_step() advances by one snapshot
void input_reset(uint16_t center_x, uint16_t center_y);
void input_step(const input_raw_t *raw);

bool  input_pressed(button_t b);      // only on the update it went down
bool  input_down(button_t b);         // every update while down
bool  input_released(button_t b);     // only on the update it went up
bool  input_held(button_t b);         // every update once down for INPUT_HOLD_MS, until release
bool  input_hold_started(button_t b); // only on the update input_held() became true
float input_joy_x(void);              // -1.0 (left) .. 1.0 (right)
float input_joy_y(void);              // -1.0 (down) .. 1.0 (up)

// ---- Touch (see doc/plans/touch-input.md) ----------------------------------------------
// Three ways to read it, from least to most processed:
//   touch_raw()   the last controller sample: raw 12 bit position and pressure
//   touch_state() where the finger is now, plus down / pressed / released and movement
//   touch_poll()  finished gestures (taps and swipes, with where they started), in order

// One sample from the controller, as filled in by touch_hw.c and read by touch_step()
typedef struct {
    bool     contact;   // finger on the glass: pressure above TOUCH_PRESSURE_MIN
    uint16_t raw_x;     // XPT2046 12 bit (0..4095), median of a few reads. Meaningless without contact
    uint16_t raw_y;
    uint16_t pressure;  // from Z1 and Z2, 0 when there is no contact
    uint32_t ms;        // timestamp of the sample, for hold time and gesture timing
} touch_raw_t;

typedef enum {
    TOUCH_GESTURE_NONE = 0,
    TOUCH_GESTURE_TAP,
    TOUCH_GESTURE_LONG_PRESS,   // fires once while the finger is still down, and then no tap on release
    TOUCH_GESTURE_SWIPE_LEFT,   // swipes are named for the way the finger moved on the screen
    TOUCH_GESTURE_SWIPE_RIGHT,
    TOUCH_GESTURE_SWIPE_UP,
    TOUCH_GESTURE_SWIPE_DOWN
} touch_gesture_t;

// What a game reads every frame. Coordinates are screen pixels, 0..319 and 0..239
typedef struct {
    bool down;              // finger on the glass (debounced)
    bool pressed;           // went down since the last touch_update(). Can be true together with released
    bool released;          // went up since the last touch_update()
    int16_t x, y;           // position now. While not down: where the last touch ended
    int16_t dx, dy;         // movement since the last touch_update(), summed over every sample
    int16_t start_x, start_y; // where the current (or last) touch began
    uint32_t hold_ms;       // how long the current touch has been down, 0 when up
    touch_gesture_t gesture; // newest gesture that finished since the last touch_update(), or NONE.
                             // A peek only: to see every gesture, use touch_poll()
} touch_state_t;

// One finished gesture, as stored in the queue
typedef struct {
    touch_gesture_t gesture;
    int16_t  x, y;          // where it ended (for a tap: where it landed)
    int16_t  start_x, start_y;
    uint16_t duration_ms;   // finger down to finger up
    uint32_t ms;            // when it finished
} touch_event_t;

// Tuning numbers, to be confirmed on the real panel
#define TOUCH_SAMPLE_MS         10   // touch_sample() reads the controller at most this often
#define TOUCH_DEBOUNCE_SAMPLES  2    // consecutive samples before contact starts or ends
#define TOUCH_PRESSURE_MIN      300
#define TOUCH_TAP_MAX_MS        300
#define TOUCH_TAP_SLOP_PX       12   // a tap moves less than this
#define TOUCH_SWIPE_MIN_PX      40
#define TOUCH_SWIPE_MAX_MS      500
#define TOUCH_HOLD_MS           600
#define TOUCH_QUEUE_DEPTH       16
#define TOUCH_EVENT_MAX_AGE_MS  500  // touch_poll() skips gestures older than this
#define TOUCH_W 320
#define TOUCH_H 240
// Calibration: the raw range of each screen axis (after the optional swap), and orientation.
// Placeholders until measured on the panel. The host tests override them with raw = pixel
#ifndef TOUCH_SWAP_XY
#define TOUCH_SWAP_XY    1
#define TOUCH_INVERT_X   0
#define TOUCH_INVERT_Y   0
#define TOUCH_X_RAW_MIN  200
#define TOUCH_X_RAW_MAX  3900
#define TOUCH_Y_RAW_MIN  200
#define TOUCH_Y_RAW_MAX  3900
#endif

// Hardware side (touch_hw.c). touch_init() needs display_init() first, because they share
// spi1. touch_sample() reads the controller and steps the logic: call it often (at least every
// TOUCH_SAMPLE_MS, and between display blits). It skips the read if it was called too soon
void touch_init(void);
void touch_sample(void);

// Logic layer (touch.c), no hardware calls. touch_reset() forgets all state; touch_step()
// advances by one raw sample
void touch_reset(void);
void touch_step(const touch_raw_t *raw);
// Raw 0..4095 to screen pixels, clamped. Exposed for tests
void touch_map(uint16_t raw_x, uint16_t raw_y, int16_t *x, int16_t *y);

void touch_update(void);                    // once per frame: take the snapshot
const touch_state_t *touch_state(void);     // the snapshot from the last touch_update()
const touch_raw_t   *touch_raw(void);       // the latest controller sample, for apps that want raw data

bool     touch_poll(touch_event_t *ev);     // oldest queued gesture, false when there is none
void     touch_flush(void);                 // throw the queue away (after a scene change)
uint16_t touch_dropped(void);               // gestures lost to a full queue since boot (debug)

#endif
