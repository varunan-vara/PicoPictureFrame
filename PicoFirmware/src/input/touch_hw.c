#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "display/display.h"
#include "input/input.h"
#include "input/input_hw.h"

// Pins, from doc/Specification and Design.md section 3.1. spi1 is set up by display_init()
#define PIN_TP_CS  16
#define PIN_TP_IRQ 17     // low while the screen is touched
#define PIN_MISO   12
#define TOUCH_SPI  spi1
#define TOUCH_SPI_BAUD (2 * 1000 * 1000)   // the XPT2046 is too slow for the screen's speed

// XPT2046 control bytes: start bit, channel, 12 bit, differential, power down after each
// conversion (PD = 00). Keep it that way: with the ADC left on (PD = 01 or 11) the controller
// switches its pen interrupt off, and the interrupt pin is what says whether there is a touch
#define CMD_X  0xD0
#define CMD_Y  0x90
#define CMD_Z1 0xB0
#define CMD_Z2 0xC0

void touch_init(void) {
    gpio_set_function(PIN_MISO, GPIO_FUNC_SPI);   // the screen only needed MOSI and the clock
    gpio_init(PIN_TP_IRQ);
    gpio_set_dir(PIN_TP_IRQ, GPIO_IN);
    gpio_pull_up(PIN_TP_IRQ);
    touch_reset();
}

// Call with the baud rate already slowed and TP_CS low
static uint16_t read_channel(uint8_t cmd) {
    uint8_t tx[3] = { cmd, 0, 0 }, rx[3];
    spi_write_read_blocking(TOUCH_SPI, tx, rx, 3);
    return (uint16_t)((((rx[1] << 8) | rx[2]) >> 3) & 0x0FFF);
}

static uint16_t median3(uint16_t a, uint16_t b, uint16_t c) {
    if (a > b) { uint16_t t = a; a = b; b = t; }
    if (b > c) b = c;
    return a > b ? a : b;
}

// The panel needs a moment after its drive switches to a new axis, so the first conversion
// of each axis is thrown away and the next three are taken from the same axis
static uint16_t read_axis(uint8_t cmd) {
    (void)read_channel(cmd);
    uint16_t a = read_channel(cmd), b = read_channel(cmd), c = read_channel(cmd);
    return median3(a, b, c);
}

void touch_hw_read(touch_raw_t *raw) {
    raw->ms = to_ms_since_boot(get_absolute_time());
    raw->contact = false;
    raw->raw_x = raw->raw_y = raw->pressure = 0;
    // The pressure reading alone is not reliable: an untouched panel read about 4100 here
    if (gpio_get(PIN_TP_IRQ)) return;             // nobody is touching: leave the bus alone

    // The screen is sent by DMA, which never reads the receive FIFO, so the last blit leaves
    // stale bytes in it. Without this, every reply below is read one stale byte late
    while (spi_is_readable(TOUCH_SPI)) (void)spi_get_hw(TOUCH_SPI)->dr;
    spi_get_hw(TOUCH_SPI)->icr = SPI_SSPICR_RORIC_BITS;   // clear the overrun flag
    spi_set_baudrate(TOUCH_SPI, TOUCH_SPI_BAUD);
    gpio_put(PIN_TP_CS, 0);
    // Pressure first: a light or bouncing touch gives wild positions, so don't read them
    (void)read_channel(CMD_Z1);
    uint16_t z1 = read_channel(CMD_Z1), z2 = read_channel(CMD_Z2);
    // Z1 rises and Z2 falls with pressure (about 0 and 4095 when untouched)
    raw->pressure = z1 ? (uint16_t)(z1 + 4095 - z2) : 0;
    if (raw->pressure > TOUCH_PRESSURE_MIN) {
        raw->raw_x = read_axis(CMD_X);
        raw->raw_y = read_axis(CMD_Y);
        raw->contact = true;
    }
    gpio_put(PIN_TP_CS, 1);
    spi_set_baudrate(TOUCH_SPI, LCD_SPI_BAUD);
}

void touch_sample(void) {
    static uint32_t last_ms = 0;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (last_ms && now - last_ms < TOUCH_SAMPLE_MS) return;
    last_ms = now;
    touch_raw_t raw;
    touch_hw_read(&raw);
    touch_step(&raw);
}

void touch_debug_poll(void) {
    static const char *names[] = { "none", "TAP", "LONG", "SWIPE left", "SWIPE right", "SWIPE up", "SWIPE down" };
    static uint32_t last_ms = 0;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    touch_event_t ev;
    while (touch_poll(&ev)) {
        printf("[%8lu] touch %s at %d,%d from %d,%d (%u ms)\n", (unsigned long)now, names[ev.gesture],
               ev.x, ev.y, ev.start_x, ev.start_y, ev.duration_ms);
    }
    const touch_raw_t *raw = touch_raw();
    // Not touched, or touched too lightly. Once a second, so a stuck pen interrupt shows up
    static uint32_t idle_ms = 0;
    if (!raw->contact && now - idle_ms >= 1000) {
        idle_ms = now;
        printf("[%8lu] touch none: irq=%d pressure=%u (needs > %d)\n", (unsigned long)now,
               gpio_get(PIN_TP_IRQ), raw->pressure, TOUCH_PRESSURE_MIN);
    }
    if (raw->contact && raw->ms != last_ms) {     // every sample while touched, to see how the position moves
        last_ms = raw->ms;
        const touch_state_t *t = touch_state();
        printf("[%8lu] touch raw %4u,%4u pressure %4u -> x=%3d y=%3d down=%d dx=%+d dy=%+d hold=%lu\n",
               (unsigned long)raw->ms, raw->raw_x, raw->raw_y, raw->pressure, t->x, t->y, t->down,
               t->dx, t->dy, (unsigned long)t->hold_ms);
    }
}
