#ifndef FAULT_SCREEN_H
#define FAULT_SCREEN_H

#include "display/canvas.h"
#include "boot/fault.h"

// Draws the fault screen on the canvas and sends it to the display: a red title bar, what
// happened, what to do, and the detail (file name or Lua message, which may span lines). Drawn in
// C on purpose: it has to work when no Lua and no card can be trusted. footer is one line at the bottom
void fault_screen_show(canvas_t *c, fault_t f, const char *detail, const char *footer);

#endif
