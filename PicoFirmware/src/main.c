// Firmware entry point: bring up the hardware, then hand over to the boot sequence on core 1
// (doc/spec/boot.md). The older C benchmark with the Lua spike is src/spike/spike_main.c,
// selected with `cmake -DPFB_SPIKE=ON`.
#include "pico/stdlib.h"
#include "boot/boot.h"
#include "boot/supervisor.h"
#include "display/display.h"
#include "input/input.h"
#include "input/input_hw.h"

// The two canvases are static, so their memory is accounted for at build time: the launcher draws
// full-res (320x240), games half-res (160x120, doubled by the blit)
static uint16_t full_px[LCD_WIDTH * LCD_HEIGHT];
static uint16_t half_px[(LCD_WIDTH / 2) * (LCD_HEIGHT / 2)];
static canvas_t full = { full_px, LCD_WIDTH, LCD_HEIGHT };
static canvas_t half = { half_px, LCD_WIDTH / 2, LCD_HEIGHT / 2 };

static void firmware(void) { boot_run(&full, &half); }

int main(void) {
    stdio_init_all();
    display_init();
    input_init();                     // leave the stick alone for a moment: it measures its centre
    touch_init();                     // after display_init(): shares spi1
    supervisor_run(firmware);         // core 1 runs the firmware, core 0 watches it
}
