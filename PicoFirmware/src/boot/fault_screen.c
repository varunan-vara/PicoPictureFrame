#include <stdio.h>
#include <string.h>
#include "boot/fault_screen.h"
#include "display/display.h"
#include "display/font/gfxfont.h"
#include "display/font/fonts.h"

#define MARGIN 12

// Draws s wrapped to the width in the proportional font, returns the y after the last line
static int wrapped(canvas_t *c, int y, const char *s, const GFXfont *font, uint16_t color) {
    int width = c->w - 2 * MARGIN;
    char line[96];
    size_t len = 0;
    for (const char *p = s;;) {
        const char *end = strchr(p, ' ');
        size_t wl = end ? (size_t)(end - p) : strlen(p);
        char trial[96];
        snprintf(trial, sizeof trial, "%s%s%.*s", line, len ? " " : "", (int)wl, p);
        if (len && canvas_text_width(trial, font) > width) {
            canvas_text_prop(c, MARGIN, y, line, font, color, CANVAS_NO_BG);
            y += font->yAdvance;
            len = 0;
            line[0] = 0;
            continue;                    // try the same word on the new line
        }
        snprintf(line, sizeof line, "%s", trial);
        len = strlen(line);
        if (!end) break;
        p = end + 1;
    }
    canvas_text_prop(c, MARGIN, y, line, font, color, CANVAS_NO_BG);
    return y + font->yAdvance;
}

// The detail in the small font: breaks at newlines and at the screen edge, never more than max_lines
static void detail_lines(canvas_t *c, int y, const char *s, int max_lines, uint16_t color) {
    int per_line = (c->w - 2 * MARGIN) / Font5x7.Width;
    int line = 0;
    while (*s && line < max_lines) {
        size_t n = strcspn(s, "\n");
        if (n > (size_t)per_line) n = per_line;
        char buf[64];
        snprintf(buf, sizeof buf, "%.*s", (int)n, s);
        for (char *t = buf; *t; t++) if (*t == '\t') *t = ' ';
        canvas_text(c, MARGIN, y + line * (Font5x7.Height + 1), buf, &Font5x7, 1, color, CANVAS_NO_BG);
        line++;
        s += n;
        if (*s == '\n') s++;
    }
}

void fault_screen_show(canvas_t *c, fault_t f, const char *detail, const char *footer) {
    const fault_info_t *info = fault_info(f);
    canvas_fill_rect(c, 0, 0, c->w, c->h, RGB565(24, 26, 30));
    canvas_fill_rect(c, 0, 0, c->w, 44, RGB565(190, 50, 50));
    canvas_text_prop(c, MARGIN, 10, info->title, &Inter24, RGB565(255, 255, 255), CANVAS_NO_BG);

    int y = wrapped(c, 54, info->what, &Inter16, RGB565(235, 235, 235)) + 4;
    y = wrapped(c, y, info->fix, &Inter16, RGB565(130, 200, 255)) + 6;
    if (detail && *detail) detail_lines(c, y, detail, (c->h - 22 - y) / (Font5x7.Height + 1), RGB565(255, 200, 120));
    if (footer && *footer) canvas_text(c, MARGIN, c->h - 14, footer, &Font5x7, 1, RGB565(150, 150, 150), CANVAS_NO_BG);
    display_blit(c, 1);
}
