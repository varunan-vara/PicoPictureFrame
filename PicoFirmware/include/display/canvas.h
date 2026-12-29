#ifndef CANVAS_H
#define CANVAS_H

#include <stdint.h>
#include <stdbool.h>
#include "display/font/fonts.h"
#include "display/font/gfxfont.h"

// A software framebuffer in RGB565. Draw into it, then send it with display_blit()
typedef struct {
    uint16_t *px;
    int w, h;
} canvas_t;

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

#define CANVAS_NO_BG (-1)

// 16 px squares of colours a and b, scrolled by (sx, sy). A full-canvas, per-pixel test pattern
void canvas_checkerboard(canvas_t *c, int sx, int sy, uint16_t a, uint16_t b);
void canvas_fill_rect(canvas_t *c, int x, int y, int w, int h, uint16_t color);
void canvas_rect_outline(canvas_t *c, int x, int y, int w, int h, uint16_t color);

// Everything below clips: anything outside the canvas is skipped, never written. canvas_get_pixel
// returns 0 for a point outside the canvas
void     canvas_set_pixel(canvas_t *c, int x, int y, uint16_t color);
uint16_t canvas_get_pixel(const canvas_t *c, int x, int y);
void canvas_hline(canvas_t *c, int x, int y, int len, uint16_t color);
void canvas_vline(canvas_t *c, int x, int y, int len, uint16_t color);
// From (x0, y0) to (x1, y1), both ends included, 1 pixel wide
void canvas_line(canvas_t *c, int x0, int y0, int x1, int y1, uint16_t color);
// Centre (cx, cy) and radius r in pixels. The filled circle covers the same pixels as the outline
void canvas_circle(canvas_t *c, int cx, int cy, int r, uint16_t color);
void canvas_fill_circle(canvas_t *c, int cx, int cy, int r, uint16_t color);

// Rounded rectangles. r is the corner radius, cut down to half the shorter side. Outline is 1 pixel
void canvas_round_rect(canvas_t *c, int x, int y, int w, int h, int r, uint16_t color);
void canvas_fill_round_rect(canvas_t *c, int x, int y, int w, int h, int r, uint16_t color);
// Paints only the four corner pieces that lie outside a rounded rectangle, in `color`. Draw a
// square image first, then call this with the surrounding background colour to round its corners
void canvas_round_corners(canvas_t *c, int x, int y, int w, int h, int r, uint16_t color);

// Proportional text (gfxfont.h). (x, y) is the top left of the line, so a line spans y to
// y + font->yAdvance, whatever the letters. Scale is always 1. bg is a colour, or CANVAS_NO_BG
void canvas_text_prop(canvas_t *c, int x, int y, const char *s, const GFXfont *font,
                      uint16_t fg, int32_t bg);
// Width of s in pixels, for fitting and right or centre alignment
int canvas_text_width(const char *s, const GFXfont *font);

// bg is a colour, or CANVAS_NO_BG to leave the pixels under the text alone
void canvas_text(canvas_t *c, int x, int y, const char *s, const sFONT *font,
                 int scale, uint16_t fg, int32_t bg);

#endif
