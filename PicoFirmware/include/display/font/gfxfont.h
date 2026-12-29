#ifndef GFXFONT_H
#define GFXFONT_H

#include <stdint.h>

// Proportional 1-bit fonts, made by scripts/font_to_c.py. The layout is the Adafruit GFX font
// layout (a bit-packed bitmap plus one table entry per glyph), with one field added at the end,
// `ascent`. Drawn by canvas_text_prop() in canvas.h. The monospaced sFONT fonts in fonts.h are
// drawn by canvas_text().

typedef struct {
    uint16_t bitmapOffset;  // byte offset of this glyph's bits in the bitmap
    uint8_t  width, height; // size of the glyph's bitmap in pixels (0 for a space)
    uint8_t  xAdvance;      // how far the pen moves after this glyph
    int8_t   xOffset;       // glyph's left edge relative to the pen
    int8_t   yOffset;       // glyph's top edge relative to the baseline (negative: above it)
} GFXglyph;

typedef struct {
    const uint8_t  *bitmap; // glyph bits in reading order, MSB first, no padding between rows
    const GFXglyph *glyph;  // one entry per character, first..last
    uint16_t first, last;   // character range, ' ' to '~'
    uint8_t  yAdvance;      // line height: ascent plus descent
    uint8_t  ascent;        // top of a line to the baseline
} GFXfont;

extern const GFXfont Inter24;   // Inter SemiBold, 24 px, for titles
extern const GFXfont Inter16;   // Inter Medium, 16 px, for headings

#endif
