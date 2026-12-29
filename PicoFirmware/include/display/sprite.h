#ifndef SPRITE_H
#define SPRITE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "display/canvas.h"

// A PPF1 image (see scripts/convert_png_to_bin.py) held in memory, in flash or in RAM. It points
// into the buffer it was parsed from and copies nothing, so the buffer must outlive it
typedef struct {
    const uint8_t *px;      // first pixel, 2 bytes each, row-major from the top left
    int      w, h;
    bool     keyed;         // true: pixels equal to `key` are transparent (header format 1)
    uint16_t key;           // RGB565 colour key
    bool     big_endian;    // byte order of the pixels. The header does not record it
} sprite_t;

// Checks the header and that the buffer holds all the pixels. big_endian must match how the file
// was built (build_assets.py is big-endian unless --little-endian). The canvas is native
// (little-endian) RGB565, so little-endian files draw fastest. Returns false for a bad buffer
bool sprite_from_bin(sprite_t *s, const uint8_t *data, size_t len, bool big_endian);

// Draws the sprite with its top left at (x, y), clipped to the canvas.
// overlay = false: replaces what is there, transparent pixels included. Use it for backgrounds
// overlay = true:  keeps what is there under pixels that match the colour key. Use it for characters
// A file without a colour key (format 0) has nothing transparent, so both modes do the same
void canvas_draw_sprite(canvas_t *c, const sprite_t *s, int x, int y, bool overlay);

// Same, scaled to dw x dh pixels with nearest-neighbour sampling (blocky, fast, no blending).
// Used for splash images on cards of different sizes
void canvas_draw_sprite_scaled(canvas_t *c, const sprite_t *s, int x, int y, int dw, int dh,
                               bool overlay);

// Draws only the shape of the sprite, in one colour: every pixel that is not the colour key becomes
// `color`. For single-colour icons that should follow the theme. A sprite without a colour key is
// all shape, so it fills its whole rectangle
void canvas_draw_sprite_tinted(canvas_t *c, const sprite_t *s, int x, int y, uint16_t color);

#endif
