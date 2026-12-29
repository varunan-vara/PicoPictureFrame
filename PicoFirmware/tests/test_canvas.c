// Host test for the canvas drawing functions: cc -Iinclude tests/test_canvas.c src/display/canvas.c
#include <stdio.h>
#include <string.h>
#include "display/canvas.h"

#define W 32
#define H 24
static uint16_t px[W * H];
static canvas_t c = { px, W, H };
static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static int count(void) {
    int n = 0;
    for (int i = 0; i < W * H; i++) n += px[i] != 0;
    return n;
}

int main(void) {
    canvas_set_pixel(&c, 3, 4, 7);
    CHECK(canvas_get_pixel(&c, 3, 4) == 7 && count() == 1);
    canvas_set_pixel(&c, -1, 0, 1); canvas_set_pixel(&c, W, 0, 1); canvas_set_pixel(&c, 0, H, 1);
    CHECK(count() == 1);                              // out of range writes are dropped
    CHECK(canvas_get_pixel(&c, -5, 99) == 0);

    memset(px, 0, sizeof px);
    canvas_line(&c, 0, 0, 9, 0, 1);                   // horizontal
    CHECK(count() == 10);
    memset(px, 0, sizeof px);
    canvas_line(&c, 5, 2, 5, 12, 1);                  // vertical, drawn backwards below
    canvas_line(&c, 5, 12, 5, 2, 1);
    CHECK(count() == 11);
    memset(px, 0, sizeof px);
    canvas_line(&c, 2, 2, 10, 10, 1);                 // diagonal hits both ends
    CHECK(canvas_get_pixel(&c, 2, 2) && canvas_get_pixel(&c, 10, 10) && count() == 9);
    memset(px, 0, sizeof px);
    canvas_line(&c, -50, -50, 100, 100, 1);           // clipped, must not crash
    CHECK(count() == H);

    memset(px, 0, sizeof px);
    canvas_circle(&c, 16, 12, 5, 1);
    CHECK(canvas_get_pixel(&c, 21, 12) && canvas_get_pixel(&c, 11, 12) &&
          canvas_get_pixel(&c, 16, 7) && canvas_get_pixel(&c, 16, 17) && !canvas_get_pixel(&c, 16, 12));
    memset(px, 0, sizeof px);
    canvas_fill_circle(&c, 16, 12, 5, 1);
    CHECK(canvas_get_pixel(&c, 16, 12) && canvas_get_pixel(&c, 21, 12) && !canvas_get_pixel(&c, 22, 12));
    memset(px, 0, sizeof px);
    canvas_fill_circle(&c, 0, 0, 10, 1);              // partly off the canvas
    canvas_circle(&c, 40, 30, 3, 1);                  // wholly off the canvas
    CHECK(count() > 0);

    // Rounded rectangles: a 10x10 radius-5 one is a circle, so it matches canvas_fill_circle's area
    memset(px, 0, sizeof px);
    canvas_fill_round_rect(&c, 2, 2, 20, 12, 4, 1);
    CHECK(!canvas_get_pixel(&c, 2, 2) && !canvas_get_pixel(&c, 21, 2) && !canvas_get_pixel(&c, 2, 13)
          && !canvas_get_pixel(&c, 21, 13));               // corners cut
    CHECK(canvas_get_pixel(&c, 6, 2) && canvas_get_pixel(&c, 2, 6) && canvas_get_pixel(&c, 11, 7) &&
          canvas_get_pixel(&c, 21, 6) && canvas_get_pixel(&c, 15, 13));   // edges and middle filled
    memset(px, 0, sizeof px);
    canvas_fill_round_rect(&c, 0, 0, 10, 10, 99, 1);      // radius is cut down to half the side
    CHECK(canvas_get_pixel(&c, 5, 5) && !canvas_get_pixel(&c, 0, 0) && canvas_get_pixel(&c, 5, 0));
    memset(px, 0, sizeof px);
    canvas_round_rect(&c, 2, 2, 20, 12, 4, 1);
    CHECK(canvas_get_pixel(&c, 11, 2) && canvas_get_pixel(&c, 11, 13) && canvas_get_pixel(&c, 2, 8)
          && canvas_get_pixel(&c, 21, 8) && !canvas_get_pixel(&c, 11, 8) && !canvas_get_pixel(&c, 2, 2));
    memset(px, 0, sizeof px);
    for (int i = 0; i < W * H; i++) px[i] = 5;
    canvas_round_corners(&c, 4, 4, 16, 12, 4, 9);          // only the corner pieces change
    CHECK(canvas_get_pixel(&c, 4, 4) == 9 && canvas_get_pixel(&c, 19, 15) == 9 &&
          canvas_get_pixel(&c, 12, 10) == 5 && canvas_get_pixel(&c, 8, 4) == 5 && canvas_get_pixel(&c, 3, 3) == 5);
    canvas_round_rect(&c, 1, 1, 2, 2, 3, 1);               // degenerate sizes must not crash
    canvas_round_rect(&c, 1, 1, 0, 5, 3, 1);
    canvas_fill_round_rect(&c, -10, -10, 500, 500, 8, 1);

    // Proportional text: narrow letters are narrower, and drawing stays inside the line box
    CHECK(canvas_text_width("iii", &Inter24) < canvas_text_width("HHH", &Inter24));
    CHECK(canvas_text_width("", &Inter24) == 0 && canvas_text_width("\x01\x7f", &Inter24) == 0);
    {
        static uint16_t big[120 * 60];
        canvas_t b = { big, 120, 60 };
        canvas_text_prop(&b, 10, 10, "Hi", &Inter24, 1, CANVAS_NO_BG);
        int lit = 0, outside = 0;
        for (int y = 0; y < 60; y++)
            for (int x = 0; x < 120; x++)
                if (big[y * 120 + x]) {
                    lit++;
                    if (y < 10 || y >= 10 + Inter24.yAdvance || x < 10 || x >= 10 + canvas_text_width("Hi", &Inter24)) outside++;
                }
        CHECK(lit > 50 && outside == 0);
        memset(big, 0, sizeof big);
        canvas_text_prop(&b, 5, 5, "A", &Inter16, 1, 9);                 // bg fills the advance box
        CHECK(big[5 * 120 + 5] == 9 && big[(5 + Inter16.yAdvance - 1) * 120 + 5] == 9);
        canvas_text_prop(&b, -30, -10, "Clipped", &Inter24, 1, CANVAS_NO_BG);   // partly off, must not crash
        canvas_text_prop(&b, 500, 500, "Off", &Inter24, 1, CANVAS_NO_BG);
    }

    printf(failures ? "FAILED\n" : "canvas tests passed\n");
    return failures != 0;
}
