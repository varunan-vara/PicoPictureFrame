// Input logic layer: debounce, edges, hold, dead zone. No Pico SDK calls, so it also builds
// on a laptop (see tests/test_input.py)
#include <string.h>
#include "input/input.h"

#define ADC_MAX 4095

typedef struct {
    bool down, pressed, released, held, hold_started;
    bool changed;           // false until the first edge, so boot has no debounce lockout
    uint32_t changed_ms;    // last accepted edge, which is also when a push started
} button_state_t;

static button_state_t buttons[BTN_COUNT];
static uint16_t center_x, center_y;
static float joy_x, joy_y;

static void step_button(button_state_t *s, bool raw, uint32_t ms) {
    s->pressed = s->released = s->hold_started = false;
    if (raw != s->down && (!s->changed || ms - s->changed_ms >= INPUT_DEBOUNCE_MS)) {
        s->down = raw;
        s->pressed = raw;
        s->released = !raw;
        s->held = false;
        s->changed = true;
        s->changed_ms = ms;
    }
    if (s->down && !s->held && ms - s->changed_ms >= INPUT_HOLD_MS) {
        s->held = s->hold_started = true;
    }
}

// Each side of the centre is scaled on its own, then the dead zone is cut out and the rest
// stretched so that full deflection still reaches 1.0
static float scale_axis(int raw, int center) {
    int range = raw >= center ? ADC_MAX - center : center;
    if (range <= 0) return 0.0f;
    float v = (float)(raw - center) / range;
    float mag = v < 0 ? -v : v;
    if (mag > 1.0f) mag = 1.0f;
    if (mag <= INPUT_DEAD_ZONE) return 0.0f;
    mag = (mag - INPUT_DEAD_ZONE) / (1.0f - INPUT_DEAD_ZONE);
    return v < 0 ? -mag : mag;
}

// `value` is the axis pointed towards this direction, with hysteresis around the threshold
static void step_direction(button_t b, float value, uint32_t ms) {
    bool on = buttons[b].down ? value >= INPUT_DIR_OFF : value > INPUT_DIR_ON;
    step_button(&buttons[b], on, ms);
}

void input_reset(uint16_t cx, uint16_t cy) {
    memset(buttons, 0, sizeof buttons);
    center_x = cx;
    center_y = cy;
    joy_x = joy_y = 0.0f;
}

void input_step(const input_raw_t *raw) {
    // Only the four game buttons: the power switch bit above them is ignored
    for (int b = BTN_A; b <= BTN_JOY_SW; b++) {
        step_button(&buttons[b], (raw->buttons >> b) & 1, raw->ms);
    }

    float x = scale_axis(raw->adc_x, center_x);
    float y = scale_axis(raw->adc_y, center_y);
    if (INPUT_SWAP_XY) { float t = x; x = y; y = t; }
    joy_x = INPUT_INVERT_X ? -x : x;
    joy_y = INPUT_INVERT_Y ? -y : y;

    step_direction(BTN_UP, joy_y, raw->ms);
    step_direction(BTN_DOWN, -joy_y, raw->ms);
    step_direction(BTN_LEFT, -joy_x, raw->ms);
    step_direction(BTN_RIGHT, joy_x, raw->ms);
}

bool  input_pressed(button_t b)      { return buttons[b].pressed; }
bool  input_down(button_t b)         { return buttons[b].down; }
bool  input_released(button_t b)     { return buttons[b].released; }
bool  input_held(button_t b)         { return buttons[b].held; }
bool  input_hold_started(button_t b) { return buttons[b].hold_started; }
float input_joy_x(void)              { return joy_x; }
float input_joy_y(void)              { return joy_y; }
