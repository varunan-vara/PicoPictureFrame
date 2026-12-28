#ifndef INPUT_HW_H
#define INPUT_HW_H

#include <stdint.h>
#include "input/input.h"

// Raw hardware reads for the buttons, the power switch and the joystick. No scaling, dead
// zone or debouncing here: that belongs in the logic layer (see doc/plans/input-library.md).

// Bits of the value returned by input_hw_read_buttons(). The first four are in the order of
// button_t.
#define INPUT_HW_BTN_A      (1u << 0)
#define INPUT_HW_BTN_B      (1u << 1)
#define INPUT_HW_BTN_MENU   (1u << 2)
#define INPUT_HW_BTN_JOY_SW (1u << 3)
// The soft power switch (GP6). Read here with the other pins, but it is not a game button:
// the logic layer must mask it out, and the power code acts on it (spec section 2.3).
#define INPUT_HW_PWR_SWITCH (1u << 4)

// Sets up the button and power switch pins (inputs with pull-ups) and the joystick's two
// ADC pins
void input_hw_init(void);

// One bit per input, 1 = pressed, or for the power switch 1 = switched on (already inverted
// from the active-low pins)
uint8_t input_hw_read_buttons(void);

// Joystick axes as raw 12 bit ADC values (0..4095, about 2048 when centred),
// each averaged over a few samples
void input_hw_read_adc(uint16_t *x, uint16_t *y);

// Bring-up helper: prints the joystick, button and power switch state to the USB serial port, at most
// 10 times a second. Call it as often as you like from any loop.
void input_hw_debug_print(void);

// Bring-up helper for the logic layer: call it right after input_update(). Prints a line the
// moment any button has a press, release or hold, and the joystick (-1..1) up to 10 times a
// second while it is away from the centre
void input_debug_poll(void);

// XPT2046 touch controller on spi1 (touch_init() sets it up, after display_init()). Each read
// slows the bus down for the controller and restores the screen's speed before returning
// Fills in one sample: pressure first, then the median of 3 reads per axis if pressed. With no
// touch the pen interrupt pin says so and the SPI bus is not used
void touch_hw_read(touch_raw_t *raw);

// Bring-up helper: prints each tap, swipe and long press as it finishes, and the raw sample up
// to 10 times a second while the screen is touched. Call it after touch_update()
void touch_debug_poll(void);

#endif
