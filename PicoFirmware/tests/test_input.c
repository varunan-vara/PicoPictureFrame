// Host test: replays input vectors through input.c. Format in tests/input_vectors/FORMAT.md
#include <math.h>
#include <stdio.h>
#include "input/input.h"

static unsigned mask(bool (*query)(button_t)) {
    unsigned m = 0;
    for (int b = 0; b < BTN_COUNT; b++) m |= (unsigned)query((button_t)b) << b;
    return m;
}

int main(int argc, char **argv) {
    int failures = 0;
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "r");
        if (!f) { perror(argv[a]); return 1; }
        char line[256];
        int number = 0, rows = 0;
        input_reset(2048, 2048);
        while (fgets(line, sizeof line, f)) {
            number++;
            unsigned cx, cy, ms, buttons, x, y, want[5];
            float jx, jy;
            if (sscanf(line, "# centre %u %u", &cx, &cy) == 2) { input_reset(cx, cy); continue; }
            if (line[0] == '#' || line[0] == '\n') continue;
            if (sscanf(line, "%u,%i,%u,%u,%i,%i,%i,%i,%i,%f,%f", &ms, (int *)&buttons, &x, &y,
                       (int *)&want[0], (int *)&want[1], (int *)&want[2], (int *)&want[3],
                       (int *)&want[4], &jx, &jy) != 11) {
                printf("%s:%d: bad row\n", argv[a], number);
                failures++;
                continue;
            }
            input_raw_t raw = { (uint8_t)buttons, (uint16_t)x, (uint16_t)y, ms };
            input_step(&raw);
            rows++;
            unsigned got[5] = { mask(input_pressed), mask(input_down), mask(input_released),
                                mask(input_held), mask(input_hold_started) };
            static const char *names[5] = { "pressed", "down", "released", "held", "hold_started" };
            for (int i = 0; i < 5; i++) {
                if (got[i] != want[i]) {
                    printf("%s:%d: %s 0x%02x, want 0x%02x\n", argv[a], number, names[i], got[i], want[i]);
                    failures++;
                }
            }
            if (fabsf(input_joy_x() - jx) > 0.002f || fabsf(input_joy_y() - jy) > 0.002f) {
                printf("%s:%d: joy %.4f %.4f, want %.4f %.4f\n", argv[a], number,
                       input_joy_x(), input_joy_y(), jx, jy);
                failures++;
            }
        }
        fclose(f);
        if (rows == 0) { printf("%s: no rows\n", argv[a]); failures++; }
    }
    return failures || argc < 2;
}
