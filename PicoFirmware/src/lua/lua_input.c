// MOCK: Lua binding for the input library (plan: doc/plans/input-library.md, task T7).
// Not in CMakeLists.txt yet: it needs Lua 5.4 vendored into PicoFirmware/lib/lua/ first
// (doc/plans/lua.md, section 4). Call luaopen_input(L) once when the state is created.
#include "lua.h"
#include "lauxlib.h"
#include "input/input.h"

// The Menu button is reserved for the global menu, so it has no Lua name and is rejected
static button_t check_button(lua_State *L, int arg) {
    lua_Integer b = luaL_checkinteger(L, arg);
    luaL_argcheck(L, b >= 0 && b < BTN_COUNT && b != BTN_MENU, arg, "invalid button");
    return (button_t)b;
}

#define BUTTON_QUERY(name, fn) \
    static int l_##name(lua_State *L) { lua_pushboolean(L, fn(check_button(L, 1))); return 1; }

BUTTON_QUERY(pressed, input_pressed)
BUTTON_QUERY(down, input_down)
BUTTON_QUERY(released, input_released)
BUTTON_QUERY(held, input_held)
BUTTON_QUERY(hold_started, input_hold_started)

static int l_joy_x(lua_State *L) { lua_pushnumber(L, input_joy_x()); return 1; }
static int l_joy_y(lua_State *L) { lua_pushnumber(L, input_joy_y()); return 1; }

static const luaL_Reg input_funcs[] = {
    { "pressed", l_pressed }, { "down", l_down }, { "released", l_released },
    { "held", l_held }, { "hold_started", l_hold_started },
    { "joy_x", l_joy_x }, { "joy_y", l_joy_y },
    { NULL, NULL }
};

static const struct { const char *name; button_t value; } btn_names[] = {
    { "A", BTN_A }, { "B", BTN_B }, { "JOY_SW", BTN_JOY_SW },
    { "UP", BTN_UP }, { "DOWN", BTN_DOWN }, { "LEFT", BTN_LEFT }, { "RIGHT", BTN_RIGHT },
};

// Registers the globals `input` (functions) and `BTN` (constants)
int luaopen_input(lua_State *L) {
    luaL_newlib(L, input_funcs);
    lua_pushvalue(L, -1);
    lua_setglobal(L, "input");

    lua_newtable(L);
    for (size_t i = 0; i < sizeof btn_names / sizeof btn_names[0]; i++) {
        lua_pushinteger(L, btn_names[i].value);
        lua_setfield(L, -2, btn_names[i].name);
    }
    lua_setglobal(L, "BTN");
    return 1;
}
