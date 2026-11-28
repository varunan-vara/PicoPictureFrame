#ifndef INPUT_H
#define INPUT_H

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

#endif
