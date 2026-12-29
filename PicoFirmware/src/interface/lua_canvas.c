// Lua binding for the canvas (plan: doc/plans/lua.md, section 5). Only what the spike needs for
// now: shapes, text with any font, a test sprite and a checkerboard background.
// luaopen_canvas() registers the global `canvas`; lua_canvas_target() chooses what it draws on.
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "display/canvas.h"
#include "display/sprite.h"
#include "display/font/fonts.h"
#include "display/font/gfxfont.h"
#include "interface/lua_canvas.h"

#define SPRITE_MT "sprite"

static canvas_t *target;

void lua_canvas_target(canvas_t *c) { target = c; }

// Coordinates must be integers, like the simulator: 12.5 is an error, 12.0 is fine
#define INT(n) ((int)luaL_checkinteger(L, (n)))
#define COLOR(n) ((uint16_t)luaL_checkinteger(L, (n)))

static const struct { const char *name; const sFONT *font; } mono_fonts[] = {
    { "5x7", &Font5x7 }, { "8", &Font8 }, { "16", &Font16 }, { "20", &Font20 }, { "24", &Font24 },
};
static const struct { const char *name; const GFXfont *font; } prop_fonts[] = {
    { "inter16", &Inter16 }, { "inter24", &Inter24 },
};

// Exactly one of the two is set
typedef struct { const sFONT *mono; const GFXfont *prop; } font_t;

static font_t check_font(lua_State *L, int arg) {
    const char *name = luaL_optstring(L, arg, "5x7");
    for (size_t i = 0; i < sizeof mono_fonts / sizeof mono_fonts[0]; i++)
        if (!strcmp(name, mono_fonts[i].name)) return (font_t){ mono_fonts[i].font, NULL };
    for (size_t i = 0; i < sizeof prop_fonts / sizeof prop_fonts[0]; i++)
        if (!strcmp(name, prop_fonts[i].name)) return (font_t){ NULL, prop_fonts[i].font };
    luaL_argerror(L, arg, "unknown font");
    return (font_t){ 0 };
}

static int l_fill_rect(lua_State *L) {
    canvas_fill_rect(target, INT(1), INT(2), INT(3), INT(4), COLOR(5));
    return 0;
}

static int l_rect_outline(lua_State *L) {
    canvas_rect_outline(target, INT(1), INT(2), INT(3), INT(4), COLOR(5));
    return 0;
}

static int l_fill_circle(lua_State *L) {
    canvas_fill_circle(target, INT(1), INT(2), INT(3), COLOR(4));
    return 0;
}

// canvas.text(x, y, str, scale, fg, bg, font): bg is nil for transparent. Inter fonts ignore scale
static int l_text(lua_State *L) {
    int x = INT(1), y = INT(2), scale = INT(4);
    const char *s = luaL_checkstring(L, 3);
    uint16_t fg = COLOR(5);
    int32_t bg = lua_isnoneornil(L, 6) ? CANVAS_NO_BG : COLOR(6);
    font_t f = check_font(L, 7);
    if (f.prop) canvas_text_prop(target, x, y, s, f.prop, fg, bg);
    else canvas_text(target, x, y, s, f.mono, scale, fg, bg);
    return 0;
}

// canvas.text_size(str, font, scale) -> width, height
static int l_text_size(lua_State *L) {
    const char *s = luaL_checkstring(L, 1);
    font_t f = check_font(L, 2);
    int scale = (int)luaL_optinteger(L, 3, 1);
    if (f.prop) {
        lua_pushinteger(L, canvas_text_width(s, f.prop));
        lua_pushinteger(L, f.prop->yAdvance);
    } else {
        lua_pushinteger(L, (lua_Integer)strlen(s) * f.mono->Width * scale);
        lua_pushinteger(L, f.mono->Height * scale);
    }
    return 2;
}

static int l_checkerboard(lua_State *L) {
    canvas_checkerboard(target, INT(1), INT(2), COLOR(3), COLOR(4));
    return 0;
}

// Spike only: a keyed square sprite made in memory, standing in for `assets.load`. The pixels
// follow the struct inside the userdata, so the garbage collector owns them
static int l_test_sprite(lua_State *L) {
    int size = INT(1);
    uint16_t color = COLOR(2);
    uint16_t key = 0xF81F;
    sprite_t *s = lua_newuserdatauv(L, sizeof *s + (size_t)size * size * 2, 0);
    uint16_t *px = (uint16_t *)(s + 1);
    for (int i = 0; i < size * size; i++) {
        int x = i % size, y = i / size;
        int edge = x == 0 || y == 0 || x == size - 1 || y == size - 1;
        int corner = (x == 0 || x == size - 1) && (y == 0 || y == size - 1);   // cut the corners: keyed pixels
        px[i] = corner ? key : edge ? 0x0000 : color;
    }
    *s = (sprite_t){ (const uint8_t *)px, size, size, true, key, false };
    luaL_setmetatable(L, SPRITE_MT);
    return 1;
}

static int l_draw_sprite(lua_State *L) {
    sprite_t *s = luaL_checkudata(L, 1, SPRITE_MT);
    canvas_draw_sprite(target, s, INT(2), INT(3), true);
    return 0;
}

// The shapes. Each takes integers and a colour, like the simulator (simulator/luahost.py)
static int l_round_rect(lua_State *L)      { canvas_round_rect(target, INT(1), INT(2), INT(3), INT(4), INT(5), COLOR(6)); return 0; }
static int l_fill_round_rect(lua_State *L) { canvas_fill_round_rect(target, INT(1), INT(2), INT(3), INT(4), INT(5), COLOR(6)); return 0; }
static int l_round_corners(lua_State *L)   { canvas_round_corners(target, INT(1), INT(2), INT(3), INT(4), INT(5), COLOR(6)); return 0; }
static int l_circle(lua_State *L)          { canvas_circle(target, INT(1), INT(2), INT(3), COLOR(4)); return 0; }
static int l_line(lua_State *L)            { canvas_line(target, INT(1), INT(2), INT(3), INT(4), COLOR(5)); return 0; }
static int l_hline(lua_State *L)           { canvas_hline(target, INT(1), INT(2), INT(3), COLOR(4)); return 0; }
static int l_vline(lua_State *L)           { canvas_vline(target, INT(1), INT(2), INT(3), COLOR(4)); return 0; }
static int l_set_pixel(lua_State *L)       { canvas_set_pixel(target, INT(1), INT(2), COLOR(3)); return 0; }

static int l_draw_sprite_scaled(lua_State *L) {
    sprite_t *s = luaL_checkudata(L, 1, SPRITE_MT);
    canvas_draw_sprite_scaled(target, s, INT(2), INT(3), INT(4), INT(5), lua_toboolean(L, 6));
    return 0;
}

static int l_draw_sprite_tinted(lua_State *L) {
    sprite_t *s = luaL_checkudata(L, 1, SPRITE_MT);
    canvas_draw_sprite_tinted(target, s, INT(2), INT(3), COLOR(4));
    return 0;
}

// A sprite whose pixels are a PPF1 file the caller reads in. The bytes live in the userdata, so
// they count against the Lua heap and go away with the sprite
void *lua_canvas_new_sprite(lua_State *L, size_t len) {
    sprite_t *s = lua_newuserdatauv(L, sizeof *s + len, 0);
    memset(s, 0, sizeof *s);
    luaL_setmetatable(L, SPRITE_MT);
    return s + 1;
}

bool lua_canvas_init_sprite(lua_State *L, int idx, size_t len) {
    sprite_t *s = luaL_checkudata(L, idx, SPRITE_MT);
    return sprite_from_bin(s, (const uint8_t *)(s + 1), len, true);   // build_assets.py makes big-endian files
}

static const luaL_Reg canvas_funcs[] = {
    { "round_rect", l_round_rect }, { "fill_round_rect", l_fill_round_rect }, { "round_corners", l_round_corners },
    { "circle", l_circle }, { "line", l_line }, { "hline", l_hline }, { "vline", l_vline }, { "set_pixel", l_set_pixel },
    { "draw_sprite_scaled", l_draw_sprite_scaled }, { "draw_sprite_tinted", l_draw_sprite_tinted },
    { "fill_rect", l_fill_rect }, { "rect_outline", l_rect_outline }, { "fill_circle", l_fill_circle },
    { "text", l_text }, { "text_size", l_text_size }, { "checkerboard", l_checkerboard },
    { "test_sprite", l_test_sprite }, { "draw_sprite", l_draw_sprite },
    { NULL, NULL }
};

int luaopen_canvas(lua_State *L) {
    luaL_newmetatable(L, SPRITE_MT);
    lua_pop(L, 1);
    luaL_newlib(L, canvas_funcs);
    lua_pushvalue(L, -1);
    lua_setglobal(L, "canvas");
    return 1;
}
