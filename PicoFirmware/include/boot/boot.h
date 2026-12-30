#ifndef BOOT_H
#define BOOT_H

#include "display/canvas.h"

// The firmware's whole life after the hardware is up (doc/spec/boot.md): mount the card, check
// the launcher, run it, and when anything is wrong show the fault screen and keep checking.
// Runs on core 1. Never returns
void boot_run(canvas_t *full, canvas_t *half);

#endif
