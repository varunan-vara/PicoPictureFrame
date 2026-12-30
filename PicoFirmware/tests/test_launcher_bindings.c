// Runs the real launcher.lua against the C canvas binding, with the other engine tables stubbed in
// Lua. Catches a canvas function the launcher calls that the firmware does not have, and
// argument mistakes (a float where the C side wants an integer).
// cc -std=c11 -Iinclude -Ilib/lua -Isrc tests/test_launcher_bindings.c src/interface/lua_canvas.c \
//    src/display/sprite.c src/display/canvas.c src/display/font/*.c lib/lua/*.c -lm
#include <stdio.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "interface/lua_canvas.h"

static const char *prelude =
    "local base = 'src/launcher/'\n"
    "function require(name) return dofile(base .. name:gsub('%.', '/') .. '.lua') end\n"
    "function rgb565(r, g, b) return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3) end\n"
    "time = { ms = function() return 0 end }\n"
    "BTN = { A = 0, B = 1, JOY_SW = 3, UP = 4, DOWN = 5, LEFT = 6, RIGHT = 7 }\n"
    "local script = {}\n"
    "input = { pressed = function(b) return script[b] == true end, held = function() return false end,\n"
    "          down = function() return false end, released = function() return false end,\n"
    "          hold_started = function() return false end, joy_x = function() return 0.0 end, joy_y = function() return 0.0 end }\n"
    "function press(b) script[b] = true end\n"
    "function release() script = {} end\n"
    "touch = { TAP = 1, LONG_PRESS = 2, SWIPE_LEFT = 3, SWIPE_RIGHT = 4, SWIPE_UP = 5, SWIPE_DOWN = 6,\n"
    "          poll = function() end, flush = function() end }\n"
    "assets = { load = function(n) return canvas.test_sprite(24, 0) end }\n"
    "system = { apps = function() return {\n"
    "    { id = 'a', name = 'App 1', version = 1, api = 1, can_start = true },\n"
    "    { id = 'b', name = 'A rather long application name', version = 1, api = 1, can_start = true } } end,\n"
    "  launch = function() return 'no apps yet, so this is a long error message to wrap over a few lines' end,\n"
    "  last_error = function() end }\n";

static int failures;
static void check(lua_State *L, int status, const char *what) {
    if (status != LUA_OK) { printf("FAIL %s: %s\n", what, lua_tostring(L, -1)); failures++; lua_pop(L, 1); }
}
static void call(lua_State *L, const char *fn, int nargs) {
    lua_getglobal(L, fn);
    if (nargs) lua_pushinteger(L, 16);
    check(L, lua_pcall(L, nargs, 0, 0), fn);
}

int main(void) {
    static uint16_t px[320 * 240];
    canvas_t c = { px, 320, 240 };
    lua_State *L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);       lua_pop(L, 1);   // the firmware opens the same four
    luaL_requiref(L, "table", luaopen_table, 1);   lua_pop(L, 1);
    luaL_requiref(L, "string", luaopen_string, 1); lua_pop(L, 1);
    luaL_requiref(L, "math", luaopen_math, 1);     lua_pop(L, 1);
    luaopen_canvas(L);
    lua_canvas_target(&c);
    lua_getglobal(L, "canvas");
    lua_pushinteger(L, 320); lua_setfield(L, -2, "width");
    lua_pushinteger(L, 240); lua_setfield(L, -2, "height");
    lua_pop(L, 1);

    check(L, luaL_dostring(L, prelude), "prelude");
    check(L, luaL_dofile(L, "src/launcher/launcher.lua"), "load launcher.lua");
    call(L, "init", 0);
    const char *keys[] = { "", "RIGHT", "RIGHT", "LEFT", "DOWN", "RIGHT", "A", "A", "B", "UP", "A" };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        if (keys[i][0]) { lua_pushfstring(L, "press(BTN.%s)", keys[i]); luaL_dostring(L, lua_tostring(L, -1)); lua_pop(L, 1); }
        for (int f = 0; f < 6; f++) { call(L, "update", 1); call(L, "draw", 0); }
        luaL_dostring(L, "release()");
    }
    int lit = 0;
    for (int i = 0; i < 320 * 240; i++) lit += px[i] != 0;
    if (lit < 1000) { printf("FAIL nothing was drawn (%d pixels)\n", lit); failures++; }
    lua_close(L);
    printf(failures ? "FAILED\n" : "launcher binding tests passed\n");
    return failures != 0;
}
