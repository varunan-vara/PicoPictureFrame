// Host test: replays touch vectors through touch.c. Format in tests/touch_vectors/FORMAT.md
// Built with the calibration set so that raw = pixel (see tests/test_touch.py)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "input/input.h"

static const char *names[] = { "none", "tap", "long", "left", "right", "up", "down" };

static int gesture_from(const char *s) {
    for (int i = 0; i < 7; i++) if (!strcmp(s, names[i])) return i;
    return -1;
}

// Splits "a,b,c" in place. Returns the number of fields
static int split(char *line, char **f, int max) {
    int n = 0;
    for (char *p = strtok(line, ",\r\n"); p && n < max; p = strtok(NULL, ",\r\n")) f[n++] = p;
    return n;
}

static int expect(const char *file, int line, const char *what, long got, long want) {
    if (got == want) return 0;
    printf("%s:%d: %s %ld, want %ld\n", file, line, what, got, want);
    return 1;
}

static int check_map(void) {
    int16_t x, y;
    int bad = 0;
    touch_map(0, 0, &x, &y);
    bad += x < 0 || x > TOUCH_W - 1 || y < 0 || y > TOUCH_H - 1;
    touch_map(4095, 4095, &x, &y);                    // far outside the panel: clamped
    bad += x < 0 || x > TOUCH_W - 1 || y < 0 || y > TOUCH_H - 1;
    touch_map(100, 50, &x, &y);                       // raw = pixel in this build
    bad += x != 100 || y != 50;
    if (bad) printf("touch_map: %d bad results\n", bad);
    return bad;
}

int main(int argc, char **argv) {
    int failures = check_map();
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "r");
        if (!f) { perror(argv[a]); return 1; }
        char line[256], *w[16];
        int number = 0, rows = 0;
        touch_reset();
        while (fgets(line, sizeof line, f)) {
            number++;
            if (line[0] == '#' || line[0] == '\n') continue;
            rows++;
            int n = split(line, w, 16);
            const char *file = argv[a];
            if (!strcmp(w[0], "s") && n == 5) {
                unsigned contact = atoi(w[2]);
                touch_raw_t raw = { contact, (uint16_t)atoi(w[3]), (uint16_t)atoi(w[4]), contact ? 1000 : 0, (uint32_t)atol(w[1]) };
                touch_step(&raw);
            } else if (!strcmp(w[0], "u") && n == 12) {
                touch_update();
                const touch_state_t *t = touch_state();
                long got[10] = { t->down, t->pressed, t->released, t->x, t->y, t->dx, t->dy,
                                 t->start_x, t->start_y, (long)t->hold_ms };
                static const char *what[10] = { "down", "pressed", "released", "x", "y", "dx", "dy",
                                                "start_x", "start_y", "hold_ms" };
                for (int i = 0; i < 10; i++) failures += expect(file, number, what[i], got[i], atol(w[i + 1]));
                failures += expect(file, number, "gesture", t->gesture, gesture_from(w[11]));
            } else if (!strcmp(w[0], "p") && (n == 2 || n == 7)) {
                touch_event_t ev;
                bool have = touch_poll(&ev);
                if (n == 2) {
                    failures += expect(file, number, "queue empty", have, 0);
                } else if (expect(file, number, "event queued", have, 1)) {
                    failures++;
                } else {
                    failures += expect(file, number, "event gesture", ev.gesture, gesture_from(w[1]));
                    failures += expect(file, number, "event x", ev.x, atol(w[2]));
                    failures += expect(file, number, "event y", ev.y, atol(w[3]));
                    failures += expect(file, number, "event start_x", ev.start_x, atol(w[4]));
                    failures += expect(file, number, "event start_y", ev.start_y, atol(w[5]));
                    failures += expect(file, number, "event duration_ms", ev.duration_ms, atol(w[6]));
                }
            } else if (!strcmp(w[0], "f") && n == 1) {
                touch_flush();
            } else if (!strcmp(w[0], "d") && n == 2) {
                failures += expect(file, number, "dropped", touch_dropped(), atol(w[1]));
            } else {
                printf("%s:%d: bad row\n", file, number);
                failures++;
            }
        }
        fclose(f);
        if (rows == 0) { printf("%s: no rows\n", argv[a]); failures++; }
    }
    return failures || argc < 2;
}
