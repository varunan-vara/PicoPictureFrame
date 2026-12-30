#ifndef LUA_HOST_H
#define LUA_HOST_H

#include <stddef.h>
#include "display/canvas.h"
#include "boot/fault.h"

// Runs the launcher (or later, an app) from a folder on the card: creates a Lua state with a
// capped heap and an instruction limit, opens only the safe libraries plus the engine tables
// (canvas, input, touch, assets, time, system), loads <root>/launcher.lua and runs
// init / update(dt) / draw every frame, sending the canvas to the screen.
//
// Does not return while the launcher runs well. Returns the fault when it stops: FAULT_LAUNCHER_LOAD
// if a script does not compile or is missing, FAULT_LAUNCHER_CRASHED for a runtime error, running out
// of memory or taking too long. msg gets the Lua message (and a traceback where there is one).
fault_t lua_host_run(const char *root, canvas_t *full, canvas_t *half, char *msg, size_t msg_len);

// The Lua heap budget and the time limits (doc/spec/boot.md, section 5)
#define LUA_HOST_HEAP_LIMIT   (96 * 1024)
#define LUA_HOST_INIT_MS      4000   // init(): loads assets from the card
#define LUA_HOST_FRAME_MS     1000   // one update() or draw(). The watchdog is the backstop beyond this
#define LUA_HOST_STABLE_FRAMES 120   // frames before the launcher counts as working

#endif
