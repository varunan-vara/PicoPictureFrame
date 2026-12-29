// See supervisor.h
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/watchdog.h"
#include "boot/supervisor.h"

#define WATCHDOG_MS     6000     // core 0 stops feeding after the heartbeat is this old: reset at once
#define STALL_MS        5000
#define CORE1_STACK     (16 * 1024)   // Lua's parser and a deep pcall chain need more than core 0's 2 KB
#define MAGIC           0x50464231u   // "PFB1": the scratch registers hold a boot counter

static volatile uint32_t beat;
static int failed_at_boot;

void heartbeat(void) { beat++; }

// The watchdog scratch registers survive a watchdog reset but not a power cycle, which is
// exactly the "crash loop, but not forever" memory we want
static void count_boot(void) {
    if (watchdog_hw->scratch[0] == MAGIC && watchdog_caused_reboot()) {
        failed_at_boot = (int)watchdog_hw->scratch[1];
    } else {
        failed_at_boot = 0;
        watchdog_hw->scratch[0] = MAGIC;
        watchdog_hw->scratch[1] = 0;
    }
}

int supervisor_failed_boots(void) { return failed_at_boot; }
void supervisor_boot_attempt(void) { watchdog_hw->scratch[0] = MAGIC; watchdog_hw->scratch[1] = failed_at_boot + 1; }
void supervisor_boot_ok(void) { watchdog_hw->scratch[1] = 0; failed_at_boot = 0; }

static uint32_t core1_stack[CORE1_STACK / 4];
static void (*firmware)(void);

static void core1_entry(void) { firmware(); while (true) tight_loop_contents(); }

void supervisor_run(void (*fn)(void)) {
    count_boot();
    firmware = fn;
    watchdog_enable(WATCHDOG_MS, true);   // paused while a debugger halts the core
    multicore_launch_core1_with_stack(core1_entry, core1_stack, sizeof core1_stack);

    uint32_t last = beat;
    absolute_time_t last_change = get_absolute_time();
    while (true) {
        sleep_ms(50);
        if (beat != last) {
            last = beat;
            last_change = get_absolute_time();
        }
        if (absolute_time_diff_us(last_change, get_absolute_time()) < STALL_MS * 1000) watchdog_update();
        // else: core 1 is stuck, so let the watchdog expire and reset the chip
    }
}
