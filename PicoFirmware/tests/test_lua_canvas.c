// Host test for the Lua canvas binding and the spike script: runs bench.lua for a few hundred
// frames at both resolutions and checks that it draws, and that bad arguments are errors.
// cc -std=c11 -Wall -Wextra -Iinclude -Ilib/lua -Isrc tests/test_lua_canvas.c src/interface/lua_canvas.c \
//    src/display/sprite.c src/display/canvas.c src/display/font/*.c lib/lua/*.c -lm
#include <stdio.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "interface/lua_canvas.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static lua_State *new_state(canvas_t *c) {
    lua_State *L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);   lua_pop(L, 1);
    luaL_requiref(L, "math", luaopen_math, 1); lua_pop(L, 1);
    luaL_requiref(L, "string", luaopen_string, 1); lua_pop(L, 1);
    luaopen_canvas(L);
    lua_canvas_target(c);
    return L;
}

static void run_bench(int w, int h) {
    static uint16_t px[320 * 240];
    canvas_t c = { px, w, h };
    memset(px, 0, sizeof px);
    lua_State *L = new_state(&c);
    CHECK(luaL_dofile(L, "src/spike/bench.lua") == LUA_OK);
    lua_getglobal(L, "init"); lua_pushinteger(L, w); lua_pushinteger(L, h);
    CHECK(lua_pcall(L, 2, 0, 0) == LUA_OK);
    for (int n = 0; n < 600; n++) {
        lua_getglobal(L, "frame"); lua_pushinteger(L, n); lua_pushnumber(L, 30.0);
        if (lua_pcall(L, 2, 0, 0) != LUA_OK) { printf("frame %d: %s\n", n, lua_tostring(L, -1)); failures++; break; }
    }
    int distinct = 0; uint16_t seen[8] = { 0 };
    for (int i = 0; i < w * h && distinct < 8; i++) {
        int known = 0;
        for (int k = 0; k < distinct; k++) known |= seen[k] == px[i];
        if (!known) seen[distinct++] = px[i];
    }
    CHECK(distinct >= 6);                       // two greens, border, player, text, sprites
    CHECK(px[0] == 0xF800);                     // the red border starts at the corner
    lua_close(L);
}

static int errors(lua_State *L, const char *code) { return luaL_dostring(L, code) != LUA_OK; }

int main(void) {
    run_bench(160, 120);
    run_bench(320, 240);

    static uint16_t px[64 * 64];
    canvas_t c = { px, 64, 64 };
    lua_State *L = new_state(&c);
    CHECK(!errors(L, "canvas.fill_rect(1, 2, 3.0, 4, 5)"));          // a whole-number float is fine
    CHECK(errors(L, "canvas.fill_rect(1, 2, 3.5, 4, 5)"));           // a fractional one is not
    CHECK(errors(L, "canvas.text(0, 0, 'x', 1, 1, nil, 'comic')"));  // unknown font
    CHECK(!errors(L, "canvas.text(0, 0, 'x', 1, 1, nil, 'inter16')"));
    CHECK(!errors(L, "assert(canvas.text_size('iii', 'inter24') < canvas.text_size('HHH', 'inter24'))"));
    CHECK(!errors(L, "local w, h = canvas.text_size('ab', '16'); assert(w == 22 and h == 16)"));
    CHECK(errors(L, "canvas.draw_sprite({}, 0, 0)"));               // not a sprite
    CHECK(!errors(L, "canvas.draw_sprite(canvas.test_sprite(8, 1), -20, 500)"));   // far off screen: clipped
    lua_close(L);

    printf(failures ? "FAILED\n" : "lua canvas tests passed\n");
    return failures != 0;
}
