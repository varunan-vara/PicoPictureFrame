#ifndef LUA_SPIKE_H
#define LUA_SPIKE_H

#include "display/canvas.h"

// Runs src/spike/bench.lua for a few seconds on each canvas and prints the numbers over USB
// serial: frame time, time in Lua, longest frame, Lua heap. See doc/plans/lua.md, section 8
void lua_spike_run(canvas_t *half, canvas_t *full);

#endif
