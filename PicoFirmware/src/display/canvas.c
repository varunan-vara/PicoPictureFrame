#include <stddef.h>
#include "display/canvas.h"

void canvas_fill_rect(canvas_t *c, int x, int y, int w, int h, uint16_t color) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w;
    int y1 = y + h > c->h ? c->h : y + h;

    for (int row = y0; row < y1; row++) {
        uint16_t *p = &c->px[row * c->w];
        for (int col = x0; col < x1; col++) p[col] = color;
    }
}

void canvas_rect_outline(canvas_t *c, int x, int y, int w, int h, uint16_t color) {
    canvas_fill_rect(c, x, y, w, 1, color);
    canvas_fill_rect(c, x, y + h - 1, w, 1, color);
    canvas_fill_rect(c, x, y, 1, h, color);
    canvas_fill_rect(c, x + w - 1, y, 1, h, color);
}

void canvas_set_pixel(canvas_t *c, int x, int y, uint16_t color) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) return;
    c->px[y * c->w + x] = color;
}

uint16_t canvas_get_pixel(const canvas_t *c, int x, int y) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) return 0;
    return c->px[y * c->w + x];
}

void canvas_hline(canvas_t *c, int x, int y, int len, uint16_t color) {
    canvas_fill_rect(c, x, y, len, 1, color);
}

void canvas_vline(canvas_t *c, int x, int y, int len, uint16_t color) {
    canvas_fill_rect(c, x, y, 1, len, color);
}

// Bresenham. Each pixel is clipped on its own, so a line that starts or ends off the canvas
// still draws its visible part (cost is the length of the whole line, not just the visible part)
void canvas_line(canvas_t *c, int x0, int y0, int x1, int y1, uint16_t color) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;     // negative
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        canvas_set_pixel(c, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

// Midpoint circle: walks one octant and mirrors each point into the other seven
void canvas_circle(canvas_t *c, int cx, int cy, int r, uint16_t color) {
    if (r < 0) return;
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        canvas_set_pixel(c, cx + x, cy + y, color);
        canvas_set_pixel(c, cx - x, cy + y, color);
        canvas_set_pixel(c, cx + x, cy - y, color);
        canvas_set_pixel(c, cx - x, cy - y, color);
        canvas_set_pixel(c, cx + y, cy + x, color);
        canvas_set_pixel(c, cx - y, cy + x, color);
        canvas_set_pixel(c, cx + y, cy - x, color);
        canvas_set_pixel(c, cx - y, cy - x, color);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}

// Same walk as canvas_circle, but each step fills the spans between the mirrored points. A span
// can be drawn twice when two steps land on the same row, which is harmless
void canvas_fill_circle(canvas_t *c, int cx, int cy, int r, uint16_t color) {
    if (r < 0) return;
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        canvas_hline(c, cx - x, cy + y, 2 * x + 1, color);
        canvas_hline(c, cx - x, cy - y, 2 * x + 1, color);
        canvas_hline(c, cx - y, cy + x, 2 * y + 1, color);
        canvas_hline(c, cx - y, cy - x, 2 * y + 1, color);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}

// Pixels cut off the left end of row `dy` (0 = top row, counted from the nearer edge) of a rounded
// corner with radius r. Integer only: a pixel is inside when its centre is within r of the arc
// centre, written in doubled units so the half-pixel offsets stay whole numbers
static int corner_inset(int r, int dy) {
    int d = 2 * (r - dy) - 1;
    int px = 0;
    while (px < r) {
        int e = 2 * (r - px) - 1;
        if (d * d + e * e <= 4 * r * r) break;
        px++;
    }
    return px;
}

static int clamp_radius(int w, int h, int r) {
    int max = (w < h ? w : h) / 2;
    return r < 0 ? 0 : r > max ? max : r;
}

// Row `row` of a w x h rounded rectangle covers [*x0, *x1) across the width
static void round_span(int w, int h, int r, int row, int *x0, int *x1) {
    int near = row < h - 1 - row ? row : h - 1 - row;
    int inset = near < r ? corner_inset(r, near) : 0;
    *x0 = inset;
    *x1 = w - inset;
}

void canvas_fill_round_rect(canvas_t *c, int x, int y, int w, int h, int r, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    r = clamp_radius(w, h, r);
    for (int row = 0; row < h; row++) {
        int x0, x1;
        round_span(w, h, r, row, &x0, &x1);
        canvas_hline(c, x + x0, y + row, x1 - x0, color);
    }
}

void canvas_round_corners(canvas_t *c, int x, int y, int w, int h, int r, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    r = clamp_radius(w, h, r);
    for (int row = 0; row < r && row < h; row++) {
        int x0, x1;
        round_span(w, h, r, row, &x0, &x1);
        for (int py = y + row, k = 0; k < 2; k++, py = y + h - 1 - row) {
            canvas_hline(c, x, py, x0, color);
            canvas_hline(c, x + x1, py, w - x1, color);
        }
    }
}

// The outline is the outer shape minus the same shape shrunk by one pixel on every side
void canvas_round_rect(canvas_t *c, int x, int y, int w, int h, int r, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    r = clamp_radius(w, h, r);
    int ir = clamp_radius(w - 2, h - 2, r - 1);
    for (int row = 0; row < h; row++) {
        int ox0, ox1;
        round_span(w, h, r, row, &ox0, &ox1);
        if (row == 0 || row == h - 1 || w < 3 || h < 3) {
            canvas_hline(c, x + ox0, y + row, ox1 - ox0, color);
            continue;
        }
        int ix0, ix1;
        round_span(w - 2, h - 2, ir, row - 1, &ix0, &ix1);
        ix0 += 1; ix1 += 1;                       // back into the outer rectangle's columns
        canvas_hline(c, x + ox0, y + row, ix0 - ox0, color);
        canvas_hline(c, x + ix1, y + row, ox1 - ix1, color);
    }
}

void canvas_text(canvas_t *c, int x, int y, const char *s, const sFONT *font,
                 int scale, uint16_t fg, int32_t bg) {
    int row_bytes = (font->Width + 7) / 8;
    // Fast path: at scale 1 write pixels directly, clipping once per glyph
    // instead of calling canvas_fill_rect for every font pixel
    bool direct = scale == 1;

    for (; *s; s++, x += font->Width * scale) {
        if (*s < ' ' || *s > '~') continue;
        const uint8_t *glyph = &font->table[(*s - ' ') * font->Height * row_bytes];

        if (direct) {
            if (x >= c->w || x + font->Width <= 0) continue;
            int col0 = x < 0 ? -x : 0;
            int col1 = x + font->Width > c->w ? c->w - x : font->Width;
            for (int row = 0; row < font->Height; row++) {
                int py = y + row;
                if (py < 0 || py >= c->h) continue;
                uint16_t *dst = &c->px[py * c->w + x];
                for (int col = col0; col < col1; col++) {
                    if (glyph[row * row_bytes + col / 8] & (0x80 >> (col % 8))) dst[col] = fg;
                    else if (bg != CANVAS_NO_BG) dst[col] = (uint16_t)bg;
                }
            }
            continue;
        }

        for (int row = 0; row < font->Height; row++) {
            for (int col = 0; col < font->Width; col++) {
                bool on = glyph[row * row_bytes + col / 8] & (0x80 >> (col % 8));
                if (on) {
                    canvas_fill_rect(c, x + col * scale, y + row * scale, scale, scale, fg);
                } else if (bg != CANVAS_NO_BG) {
                    canvas_fill_rect(c, x + col * scale, y + row * scale, scale, scale, (uint16_t)bg);
                }
            }
        }
    }
}

static const GFXglyph *prop_glyph(const GFXfont *font, char ch) {
    return (uint8_t)ch < font->first || (uint8_t)ch > font->last ? NULL : &font->glyph[(uint8_t)ch - font->first];
}

int canvas_text_width(const char *s, const GFXfont *font) {
    int width = 0;
    for (; *s; s++) {
        const GFXglyph *g = prop_glyph(font, *s);
        if (g) width += g->xAdvance;
    }
    return width;
}

void canvas_text_prop(canvas_t *c, int x, int y, const char *s, const GFXfont *font,
                      uint16_t fg, int32_t bg) {
    int baseline = y + font->ascent;
    for (; *s; s++) {
        const GFXglyph *g = prop_glyph(font, *s);
        if (!g) continue;
        if (bg != CANVAS_NO_BG) canvas_fill_rect(c, x, y, g->xAdvance, font->yAdvance, (uint16_t)bg);

        const uint8_t *bits = font->bitmap + g->bitmapOffset;
        int gx = x + g->xOffset, gy = baseline + g->yOffset;
        for (int row = 0; row < g->height; row++) {
            int py = gy + row;
            if (py < 0 || py >= c->h) continue;
            for (int col = 0; col < g->width; col++) {
                int px = gx + col;
                int bit = row * g->width + col;
                if (px >= 0 && px < c->w && (bits[bit >> 3] & (0x80 >> (bit & 7)))) c->px[py * c->w + px] = fg;
            }
        }
        x += g->xAdvance;
    }
}

void canvas_checkerboard(canvas_t *c, int sx, int sy, uint16_t a, uint16_t b) {
    for (int y = 0; y < c->h; y++)
        for (int x = 0; x < c->w; x++)
            c->px[y * c->w + x] = (((x + sx) >> 4) ^ ((y + sy) >> 4)) & 1 ? a : b;
}
