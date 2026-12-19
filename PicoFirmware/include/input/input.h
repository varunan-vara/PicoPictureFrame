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

#endif
