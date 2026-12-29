// Host test: cc -Iinclude tests/test_sprite.c src/display/sprite.c src/display/canvas.c src/display/font/*.c
#include <stdio.h>
#include <string.h>
#include "display/sprite.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

#define KEY 0xF81F
// 2x1 image: a red pixel (0xF800) and a keyed one, built big-endian then little-endian
static const uint8_t be[] = { 'P','P','F','1', 2,0, 1,0, 1, 1, 0x1F,0xF8, 0xF8,0x00, 0xF8,0x1F };
static const uint8_t le[] = { 'P','P','F','1', 2,0, 1,0, 1, 1, 0x1F,0xF8, 0x00,0xF8, 0x1F,0xF8 };

int main(void) {
    uint16_t px[4 * 2];
    canvas_t c = { px, 4, 2 };
    sprite_t s;

    CHECK(!sprite_from_bin(&s, be, 10, true));                 // too short
    CHECK(!sprite_from_bin(&s, be, sizeof be - 1, true));      // pixels cut off
    uint8_t bad[sizeof be]; memcpy(bad, be, sizeof be); bad[0] = 'X';
    CHECK(!sprite_from_bin(&s, bad, sizeof bad, true));        // wrong magic

    CHECK(sprite_from_bin(&s, be, sizeof be, true) && s.w == 2 && s.h == 1 && s.keyed && s.key == KEY);

    for (int i = 0; i < 8; i++) px[i] = 0x1234;
    canvas_draw_sprite(&c, &s, 1, 1, false);                   // replace: key pixel is written too
    CHECK(px[4 + 1] == 0xF800 && px[4 + 2] == KEY && px[0] == 0x1234);

    for (int i = 0; i < 8; i++) px[i] = 0x1234;
    canvas_draw_sprite(&c, &s, 1, 1, true);                    // overlay: key pixel keeps the old one
    CHECK(px[4 + 1] == 0xF800 && px[4 + 2] == 0x1234);

    CHECK(sprite_from_bin(&s, le, sizeof le, false));          // same picture, little-endian
    for (int i = 0; i < 8; i++) px[i] = 0x1234;
    canvas_draw_sprite(&c, &s, 0, 0, true);
    CHECK(px[0] == 0xF800 && px[1] == 0x1234);

    for (int i = 0; i < 8; i++) px[i] = 0x1234;               // clipping: partly and wholly outside
    canvas_draw_sprite(&c, &s, -1, 0, false);
    CHECK(px[0] == KEY && px[1] == 0x1234);
    canvas_draw_sprite(&c, &s, 3, 1, false);
    CHECK(px[7] == 0xF800);
    canvas_draw_sprite(&c, &s, 9, 9, false);
    canvas_draw_sprite(&c, &s, -9, -9, false);

    // Scaled: the 2x1 image stretched to 4x2 doubles each pixel in both directions
    CHECK(sprite_from_bin(&s, be, sizeof be, true));
    for (int i = 0; i < 8; i++) px[i] = 0x1234;
    canvas_draw_sprite_scaled(&c, &s, 0, 0, 4, 2, false);
    CHECK(px[0] == 0xF800 && px[1] == 0xF800 && px[2] == KEY && px[3] == KEY && px[4] == 0xF800 && px[7] == KEY);
    for (int i = 0; i < 8; i++) px[i] = 0x1234;
    canvas_draw_sprite_scaled(&c, &s, 0, 0, 4, 2, true);   // overlay keeps what is under the keyed half
    CHECK(px[0] == 0xF800 && px[2] == 0x1234);
    canvas_draw_sprite_scaled(&c, &s, -3, -1, 4, 2, false); // clipped
    canvas_draw_sprite_scaled(&c, &s, 0, 0, 0, 5, false);   // nothing to draw
    canvas_draw_sprite_scaled(&c, &s, 99, 99, 4, 2, false);

    // Tinted: the red pixel takes the new colour, the keyed one is left alone
    for (int i = 0; i < 8; i++) px[i] = 0x1234;
    canvas_draw_sprite_tinted(&c, &s, 0, 0, 0x07E0);
    CHECK(px[0] == 0x07E0 && px[1] == 0x1234);
    canvas_draw_sprite_tinted(&c, &s, -1, 5, 0x07E0);       // clipped, wholly off
    canvas_draw_sprite_tinted(&c, &s, 3, 1, 0x07E0);
    CHECK(px[7] == 0x07E0);

    printf(failures ? "FAILED\n" : "sprite tests passed\n");
    return failures != 0;
}
