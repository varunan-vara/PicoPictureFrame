#ifndef DISPLAY_TYPES_H
#define DISPLAY_TYPES_H

// Draft structs for the display driver, for review. Nothing includes this file yet, and
// display.c still uses the #defines it replaces. Each struct names the code it would replace.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "display/canvas.h"

// Wiring: the PIN_* defines at the top of display.c. The LCD, the touch controller and the SD
// card share one SPI bus and differ only in chip select, so the other two selects live here too:
// the driver must hold them high while it owns the bus (see "One owner for the shared SPI bus"
// in doc/tasks.md)
typedef struct {
    uint8_t dc;         // data (1) / command (0)
    uint8_t cs;         // LCD chip select, active low
    uint8_t clk;
    uint8_t mosi;
    uint8_t backlight;
    uint8_t reset;      // active low
    uint8_t touch_cs;
    uint8_t sd_cs;
} display_pins_t;

// The SPI link: LCD_SPI and LCD_SPI_BAUD. `bus` is an spi_inst_t*, kept as void* so this header
// needs no Pico SDK include
typedef struct {
    void    *bus;       // spi1
    uint32_t baud_hz;   // 50 MHz now. Raise once it is off the breadboard
} display_spi_t;

// One step of the panel's init sequence: what the CMD(...) lines in display_init() do. A table
// of these replaces the repeated calls, and makes the Waveshare sequence easy to diff against
// the vendor demo
typedef struct {
    uint8_t        cmd;
    uint8_t        arg_count;
    const uint8_t *args;        // arg_count bytes, NULL when arg_count is 0
    uint16_t       delay_ms;    // wait after the command (sleep out needs 120)
} display_init_step_t;

// Everything that describes the panel itself, not the board. Swapping the panel means a new one
// of these, not a new driver
typedef struct {
    uint16_t width;                        // landscape, after the rotation: 320
    uint16_t height;                       // 240
    uint8_t  madctl;                       // LCD_MADCTL, 0x60 landscape, 0xA0 for 180 degrees
    bool     big_endian_pixels;            // true: the panel wants the high byte first, so the
                                           // blit byte-swaps every RGB565 value
    const display_init_step_t *init;       // run in order
    size_t   init_len;
    uint16_t reset_low_ms;                 // reset pulse and settle times, now 50 / 50 / 120
    uint16_t reset_settle_ms;
} display_panel_t;

// A rectangle of screen pixels, both corners inclusive like the 0x2A/0x2B window commands.
// Used for the window passed to lcd_set_window() and for the dirty rectangle
typedef struct {
    uint16_t x0, y0, x1, y1;
} display_rect_t;

// What display_blit() takes today as (canvas, scale), plus a source rectangle so a dirty-rect
// send needs no new function. `scale` is 1 or 2 (every pixel doubled in both directions)
typedef struct {
    display_rect_t src;     // part of the canvas to send, in canvas pixels
    uint8_t        scale;
    int16_t        dest_x;  // where the top left lands on the screen
    int16_t        dest_y;
} display_blit_t;

// ---- Display modes (doc/plans/display-modes.md) ----------------------------------------
// The panel is always sent 320x240 pixels. A mode only changes how big the app's canvas is,
// how many buffers it gets, and the scale display_blit() applies

typedef enum {
    DISPLAY_MODE_HALF,  // mode H: 160x120 canvas doubled to 320x240, two buffers swapped each frame
    DISPLAY_MODE_FULL,  // mode F: 320x240 canvas, one buffer
    DISPLAY_MODE_COUNT
} display_mode_t;

// What a mode is: sizes and counts, no memory. These are the numbers in the table in section 1
// of the plan. `canvas_w/h` are what Lua sees as canvas.width and canvas.height
typedef struct {
    display_mode_t mode;
    uint16_t canvas_w;
    uint16_t canvas_h;
    uint8_t  scale;         // 1 or 2, the second argument of display_blit()
    uint8_t  buffer_count;  // game canvases: 2 in half-res (back and front), 1 in full-res
    bool     survives_menu; // half-res keeps the last frame while the menu is open, full-res
                            // shares its one canvas with the menu so the app must repaint
} display_mode_info_t;

// The two modes. 160x120 is LCD_WIDTH/2 x LCD_HEIGHT/2 in display.h
static const display_mode_info_t DISPLAY_HALF = {
    DISPLAY_MODE_HALF, 160, 120, 2, 2, true
};
static const display_mode_info_t DISPLAY_FULL = {
    DISPLAY_MODE_FULL, 320, 240, 1, 1, false
};

// The static pool the plan describes: sized for the larger layout (227 KB) and divided when an
// app starts, so switching modes never fragments memory. This is the part that needs your
// review: which canvases exist in which mode
typedef struct {
    canvas_t game[2];       // half-res: one is drawn into (game[back]) while the other is sent.
                            // Full-res: only game[0] is used, and it is the same memory as `menu`
    canvas_t menu;          // always 320x240: the main menu, and the global menu overlay
    uint8_t  back;          // index into game[] that core 0 draws into next, flipped by present()
    display_mode_t mode;    // the layout currently in force
} display_canvases_t;

// The driver's own state: the file-scope statics in display.c (dma_ch, linebuf). Held in one
// struct so there is a single owner to hand to core 1 (see multicore.md)
typedef struct {
    display_pins_t        pins;
    display_spi_t         spi;
    const display_panel_t *panel;
    int                   dma_channel;      // claimed with dma_claim_unused_channel()
    uint16_t             *linebuf[2];       // two rows, each up to 2 * width pixels, so one row is
                                            // built while the other is sent
    bool                  backlight_on;
    bool                  initialised;
} display_t;

#endif
