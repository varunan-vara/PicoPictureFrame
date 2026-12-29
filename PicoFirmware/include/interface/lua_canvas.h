#ifndef LUA_CANVAS_H
#define LUA_CANVAS_H

#include <stdbool.h>
#include <stddef.h>
#include "lua.h"
#include "display/canvas.h"

// Registers the global `canvas`. Call once per Lua state
int luaopen_canvas(lua_State *L);

// The canvas the Lua drawing functions draw on. Set it before calling a script's frame function
void lua_canvas_target(canvas_t *c);

// Loading a PPF1 file as a sprite: new_sprite pushes a userdata and returns room for len bytes,
// the caller fills it, and init_sprite checks the header (false: not a valid PPF1 file)
void *lua_canvas_new_sprite(lua_State *L, size_t len);
bool lua_canvas_init_sprite(lua_State *L, int idx, size_t len);

#endif
