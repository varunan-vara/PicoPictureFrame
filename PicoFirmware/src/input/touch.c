// Touch logic layer: debounce, calibration, position and movement, gestures and their queue.
// No Pico SDK calls, so it also builds on a laptop (see tests/test_touch.py).
// One thread only for now. When the sampler moves to core 1, the live struct needs the
// seqlock described in doc/plans/touch-input.md, section 4
#include <string.h>
#include "input/input.h"

static int iabs(int v) { return v < 0 ? -v : v; }

static struct {
    bool down;
    int16_t x, y, start_x, start_y;
    uint32_t start_ms, ms;              // ms is the latest sample
    uint8_t streak;                     // consecutive samples that disagree with `down`
    int16_t pend_x, pend_y;             // the first of those samples
    uint32_t pend_ms;
    bool far, long_fired;               // moved past the slop / long press already sent
    uint32_t down_count, up_count;      // only ever go up, so touch_update() can't miss an edge
    int32_t sum_dx, sum_dy;
    touch_gesture_t last_gesture;
    uint32_t gesture_count;
    touch_event_t queue[TOUCH_QUEUE_DEPTH];
    uint32_t head, tail;                // free-running: full when head - tail == depth
    uint16_t dropped;
} live;

static struct { uint32_t down, up, gestures; int32_t sum_dx, sum_dy; } seen;
static touch_state_t snapshot;
static touch_raw_t last_raw;

void touch_map(uint16_t raw_x, uint16_t raw_y, int16_t *x, int16_t *y) {
    int32_t a = TOUCH_SWAP_XY ? raw_y : raw_x;
    int32_t b = TOUCH_SWAP_XY ? raw_x : raw_y;
    int32_t px = (a - TOUCH_X_RAW_MIN) * (TOUCH_W - 1) / (TOUCH_X_RAW_MAX - TOUCH_X_RAW_MIN);
    int32_t py = (b - TOUCH_Y_RAW_MIN) * (TOUCH_H - 1) / (TOUCH_Y_RAW_MAX - TOUCH_Y_RAW_MIN);
    px = px < 0 ? 0 : px > TOUCH_W - 1 ? TOUCH_W - 1 : px;
    py = py < 0 ? 0 : py > TOUCH_H - 1 ? TOUCH_H - 1 : py;
    *x = (int16_t)(TOUCH_INVERT_X ? TOUCH_W - 1 - px : px);
    *y = (int16_t)(TOUCH_INVERT_Y ? TOUCH_H - 1 - py : py);
}

void touch_reset(void) {
    memset(&live, 0, sizeof live);
    memset(&seen, 0, sizeof seen);
    memset(&snapshot, 0, sizeof snapshot);
    memset(&last_raw, 0, sizeof last_raw);
}

static void emit(touch_gesture_t g, uint32_t ms) {
    live.last_gesture = g;
    live.gesture_count++;
    if (live.head - live.tail == TOUCH_QUEUE_DEPTH) { live.dropped++; return; }
    uint32_t d = ms - live.start_ms;
    live.queue[live.head % TOUCH_QUEUE_DEPTH] = (touch_event_t){
        g, live.x, live.y, live.start_x, live.start_y, d > 0xFFFF ? 0xFFFF : (uint16_t)d, ms };
    live.head++;
}

// Samples come about every 40 ms (once per frame), so a quick swipe is only 3 or 4 samples.
// Every one has to count
static void move(int16_t x, int16_t y, uint32_t ms) {
    live.sum_dx += x - live.x;
    live.sum_dy += y - live.y;
    live.x = x;
    live.y = y;
    if (iabs(x - live.start_x) >= TOUCH_TAP_SLOP_PX || iabs(y - live.start_y) >= TOUCH_TAP_SLOP_PX) live.far = true;
    if (!live.far && !live.long_fired && ms - live.start_ms >= TOUCH_HOLD_MS) {
        live.long_fired = true;
        emit(TOUCH_GESTURE_LONG_PRESS, ms);
    }
}

static void finger_down(int16_t x, int16_t y) {
    live.down = true;
    live.x = live.start_x = x;    // the first sample is the least reliable, so start at the second.
    live.y = live.start_y = y;    // The jump to it is not movement
    live.start_ms = live.pend_ms;
    live.far = live.long_fired = false;
    live.down_count++;
}

static void finger_up(void) {
    live.down = false;
    live.up_count++;
    uint32_t duration = live.pend_ms - live.start_ms;
    int dx = live.x - live.start_x, dy = live.y - live.start_y;
    touch_gesture_t g = TOUCH_GESTURE_NONE;
    if (live.long_fired) {
        // already reported as a long press
    } else if (duration <= TOUCH_TAP_MAX_MS && !live.far) {
        g = TOUCH_GESTURE_TAP;
    } else if (duration <= TOUCH_SWIPE_MAX_MS && (iabs(dx) >= TOUCH_SWIPE_MIN_PX || iabs(dy) >= TOUCH_SWIPE_MIN_PX)) {
        if (iabs(dx) >= iabs(dy)) g = dx > 0 ? TOUCH_GESTURE_SWIPE_RIGHT : TOUCH_GESTURE_SWIPE_LEFT;
        else                      g = dy > 0 ? TOUCH_GESTURE_SWIPE_DOWN : TOUCH_GESTURE_SWIPE_UP;
    }
    if (g != TOUCH_GESTURE_NONE) emit(g, live.pend_ms);
}

void touch_step(const touch_raw_t *raw) {
    last_raw = *raw;
    live.ms = raw->ms;
    int16_t x = 0, y = 0;
    if (raw->contact) touch_map(raw->raw_x, raw->raw_y, &x, &y);

    if (raw->contact != live.down) {
        if (live.streak++ == 0) { live.pend_x = x; live.pend_y = y; live.pend_ms = raw->ms; }
        if (live.streak >= TOUCH_DEBOUNCE_SAMPLES) {
            live.streak = 0;
            if (raw->contact) finger_down(x, y); else finger_up();
        }
    } else {
        live.streak = 0;
    }
    if (live.down && raw->contact) move(x, y, raw->ms);
}

void touch_update(void) {
    snapshot.down = live.down;
    snapshot.pressed = live.down_count != seen.down;
    snapshot.released = live.up_count != seen.up;
    snapshot.x = live.x;
    snapshot.y = live.y;
    snapshot.dx = (int16_t)(live.sum_dx - seen.sum_dx);
    snapshot.dy = (int16_t)(live.sum_dy - seen.sum_dy);
    snapshot.start_x = live.start_x;
    snapshot.start_y = live.start_y;
    snapshot.hold_ms = live.down ? live.ms - live.start_ms : 0;
    snapshot.gesture = live.gesture_count != seen.gestures ? live.last_gesture : TOUCH_GESTURE_NONE;
    seen.down = live.down_count;
    seen.up = live.up_count;
    seen.sum_dx = live.sum_dx;
    seen.sum_dy = live.sum_dy;
    seen.gestures = live.gesture_count;
}

const touch_state_t *touch_state(void) { return &snapshot; }
const touch_raw_t   *touch_raw(void)   { return &last_raw; }

bool touch_poll(touch_event_t *ev) {
    while (live.tail != live.head) {
        touch_event_t e = live.queue[live.tail % TOUCH_QUEUE_DEPTH];
        live.tail++;
        if (live.ms - e.ms > TOUCH_EVENT_MAX_AGE_MS) continue;   // stale
        *ev = e;
        return true;
    }
    return false;
}

void touch_flush(void)       { live.tail = live.head; }
uint16_t touch_dropped(void) { return live.dropped; }
