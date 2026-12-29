#include <string.h>
#include "display/sprite.h"

#define HEADER_BYTES 12
#define FORMAT_RGB565_KEYED 1

// The header fields are little-endian whatever the pixels are
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

bool sprite_from_bin(sprite_t *s, const uint8_t *data, size_t len, bool big_endian) {
    if (len < HEADER_BYTES || memcmp(data, "PPF1", 4) != 0) return false;
    int w = le16(data + 4), h = le16(data + 6);
    if (w == 0 || h == 0 || len - HEADER_BYTES < (size_t)w * h * 2) return false;
    s->w = w;
    s->h = h;
    s->keyed = data[8] == FORMAT_RGB565_KEYED;
    s->key = le16(data + 10);
    s->px = data + HEADER_BYTES;
    s->big_endian = big_endian;
    return true;
}

// Bytes can be unaligned in a file buffer, so read each pixel from its two bytes
static inline uint16_t pixel_at(const sprite_t *s, const uint8_t *p) {
    return s->big_endian ? (uint16_t)(p[0] << 8 | p[1]) : (uint16_t)(p[0] | p[1] << 8);
}

void canvas_draw_sprite(canvas_t *c, const sprite_t *s, int x, int y, bool overlay) {
    int col0 = x < 0 ? -x : 0;
    int col1 = x + s->w > c->w ? c->w - x : s->w;
    int row0 = y < 0 ? -y : 0;
    int row1 = y + s->h > c->h ? c->h - y : s->h;
    if (col0 >= col1 || row0 >= row1) return;

    bool skip_key = overlay && s->keyed;
    for (int row = row0; row < row1; row++) {
        const uint8_t *src = s->px + ((size_t)row * s->w + col0) * 2;
        uint16_t *dst = &c->px[(y + row) * c->w + x + col0];
        for (int col = col0; col < col1; col++, src += 2, dst++) {
            uint16_t p = pixel_at(s, src);
            if (skip_key && p == s->key) continue;
            *dst = p;
        }
    }
}

void canvas_draw_sprite_scaled(canvas_t *c, const sprite_t *s, int x, int y, int dw, int dh,
                               bool overlay) {
    if (dw <= 0 || dh <= 0) return;
    int col0 = x < 0 ? -x : 0;
    int col1 = x + dw > c->w ? c->w - x : dw;
    int row0 = y < 0 ? -y : 0;
    int row1 = y + dh > c->h ? c->h - y : dh;
    if (col0 >= col1 || row0 >= row1) return;

    bool skip_key = overlay && s->keyed;
    for (int row = row0; row < row1; row++) {
        int sy = (int)((int64_t)row * s->h / dh);
        const uint8_t *src_row = s->px + (size_t)sy * s->w * 2;
        uint16_t *dst = &c->px[(y + row) * c->w + x + col0];
        for (int col = col0; col < col1; col++, dst++) {
            int sx = (int)((int64_t)col * s->w / dw);
            uint16_t p = pixel_at(s, src_row + sx * 2);
            if (skip_key && p == s->key) continue;
            *dst = p;
        }
    }
}

void canvas_draw_sprite_tinted(canvas_t *c, const sprite_t *s, int x, int y, uint16_t color) {
    int col0 = x < 0 ? -x : 0;
    int col1 = x + s->w > c->w ? c->w - x : s->w;
    int row0 = y < 0 ? -y : 0;
    int row1 = y + s->h > c->h ? c->h - y : s->h;
    if (col0 >= col1 || row0 >= row1) return;

    for (int row = row0; row < row1; row++) {
        const uint8_t *src = s->px + ((size_t)row * s->w + col0) * 2;
        uint16_t *dst = &c->px[(y + row) * c->w + x + col0];
        for (int col = col0; col < col1; col++, src += 2, dst++) {
            if (s->keyed && pixel_at(s, src) == s->key) continue;
            *dst = color;
        }
    }
}
