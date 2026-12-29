#ifndef SUPERVISOR_H
#define SUPERVISOR_H

#include <stdbool.h>

// The watchdog side of the boot design (doc/spec/boot.md, section 5). Core 1 runs the firmware
// and calls heartbeat() whenever it is alive and making progress. Core 0 does nothing else than
// watch that heartbeat and feed the hardware watchdog while it keeps coming. If core 1 hangs
// (a blocking call, a wedged SD card, a Lua loop the instruction limit missed), core 0 stops
// feeding, the chip resets, and boot counts the reset as a failed attempt.

// Call often from anywhere on core 1. Cheap
void heartbeat(void);

// Starts the firmware: runs fn on core 1 with a stack big enough for Lua, and turns core 0 into
// the watchdog loop. Never returns
void supervisor_run(void (*fn)(void));

// Failed starts in a row, counted over watchdog resets (a power cycle clears it). Read once at boot
int supervisor_failed_boots(void);
// Call once the launcher has run long enough to be called working: clears the failure count
void supervisor_boot_ok(void);
// The firmware is about to start the launcher: counts one attempt, which boot_ok cancels
void supervisor_boot_attempt(void);

#endif
