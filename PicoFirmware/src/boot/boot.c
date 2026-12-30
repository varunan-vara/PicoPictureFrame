// See doc/spec/boot.md, section 3
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "boot/boot.h"
#include "boot/boot_verify.h"
#include "boot/fault_screen.h"
#include "boot/supervisor.h"
#include "input/input.h"
#include "interface/lua_host.h"
#include "storage/storage.h"

#define PRIMARY      "system/launcher"
#define BACKUP       "system/launcher.bak"
#define RETRY_MS     3000      // how often the fault screen looks for a card or a launcher again
#define MAX_FAILED   2         // resets in a row before the primary launcher is skipped
#define GIVE_UP      4         // resets in a row before the firmware stops trying and says so

typedef struct { fault_t fault; char detail[256]; } failure_t;

static fault_t from_storage(storage_status_t s) {
    return s == STORAGE_NO_CARD ? FAULT_NO_CARD : s == STORAGE_NO_FILESYSTEM ? FAULT_NO_FILESYSTEM : FAULT_CARD_ERROR;
}

// Verifies one folder and runs it. Returns only if it failed: the failure says how
static failure_t try_launcher(const char *root, canvas_t *full, canvas_t *half) {
    failure_t f = { FAULT_NONE, "" };
    f.fault = launcher_verify(root, f.detail, sizeof f.detail);
    if (f.fault != FAULT_NONE) {
        printf("boot: %s: %s (%s)\n", root, fault_info(f.fault)->title, f.detail);
        return f;
    }
    supervisor_boot_attempt();                 // cancelled by supervisor_boot_ok() once the launcher has run a while
    printf("boot: running %s\n", root);
    f.fault = lua_host_run(root, full, half, f.detail, sizeof f.detail);
    printf("boot: %s stopped: %s (%s)\n", root, fault_info(f.fault)->title, f.detail);
    return f;
}

// Waits for the next retry, or for A to be pressed, keeping the heartbeat going
static void wait_retry(void) {
    absolute_time_t end = make_timeout_time_ms(RETRY_MS);
    while (!time_reached(end)) {
        heartbeat();
        input_update();
        if (input_pressed(BTN_A)) return;
        sleep_ms(20);
    }
}

void boot_run(canvas_t *full, canvas_t *half) {
    int failed = supervisor_failed_boots();
    printf("boot: %d failed start(s) in a row\n", failed);

    failure_t shown = { FAULT_NONE, "" };
    while (true) {
        heartbeat();
        storage_status_t st = storage_mount();
        if (st != STORAGE_OK) {
            shown = (failure_t){ from_storage(st), "" };
            snprintf(shown.detail, sizeof shown.detail, "%s", storage_status_text(st));
        } else if (failed >= GIVE_UP) {
            shown = (failure_t){ FAULT_CRASH_LOOP, "" };
            snprintf(shown.detail, sizeof shown.detail, "%d resets in a row", failed);
            failed = 0;                         // next retry (A, or a power cycle) starts fresh
        } else {
            // After repeated resets the primary is the suspect, so the backup goes first
            const char *order[2] = { PRIMARY, BACKUP };
            if (failed >= MAX_FAILED) { order[0] = BACKUP; order[1] = PRIMARY; }
            failure_t r[2] = { try_launcher(order[0], full, half), try_launcher(order[1], full, half) };
            // Report the primary, the one a person can fix. A backup that is simply absent is normal
            failure_t *p = order[0] == PRIMARY ? &r[0] : &r[1], *b = p == &r[0] ? &r[1] : &r[0];
            shown = *p;
            if (b->fault != FAULT_NO_LAUNCHER)
                snprintf(shown.detail + strlen(shown.detail), sizeof shown.detail - strlen(shown.detail),
                         "\n--- backup launcher: %s ---\n%s", fault_info(b->fault)->title, b->detail);
            failed = 0;
        }
        fault_screen_show(full, shown.fault, shown.detail, "A: try again now. Checking again every few seconds.");
        wait_retry();
    }
}
