// See lua_host.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "display/display.h"
#include "input/input.h"
#include "interface/lua_canvas.h"
#include "interface/lua_host.h"
#include "storage/storage.h"
#include "boot/supervisor.h"

extern int luaopen_input(lua_State *L);

// ---- the heap: counted and capped, so "out of memory" is a Lua error and not a dead board

typedef struct { size_t used, peak, limit; } heap_t;

static void *counting_alloc(void *ud, void *ptr, size_t osize, size_t nsize) {
    heap_t *h = ud;
    if (!ptr) osize = 0;                       // for a new block, osize is a type tag
    if (nsize == 0) {
        free(ptr);
        h->used -= osize;
        return NULL;
    }
    if (h->used - osize + nsize > h->limit) return NULL;
    void *p = realloc(ptr, nsize);
    if (!p) return NULL;
    h->used += nsize - osize;
    if (h->used > h->peak) h->peak = h->used;
    return p;
}

// ---- state of the running host

static struct {
    char root[96];
    uint64_t deadline_us;                      // when the current call must be finished
    int budget_ms;                             // for the message
    char last_error[160];
} H;

static void hook(lua_State *L, lua_Debug *ar) {
    (void)ar;
    if (time_us_64() > H.deadline_us) luaL_error(L, "ran too long: more than %d ms in one call", H.budget_ms);
}

// Message handler: the error text plus a short traceback, to see where in the script it happened
static int traceback(lua_State *L) {
    const char *msg = lua_tostring(L, 1);
    luaL_traceback(L, L, msg ? msg : "(error object is not a string)", 1);
    return 1;
}

static int call(lua_State *L, int nargs, int budget_ms) {
    H.budget_ms = budget_ms;
    H.deadline_us = time_us_64() + (uint64_t)budget_ms * 1000;
    int base = lua_gettop(L) - nargs;
    lua_pushcfunction(L, traceback);
    lua_insert(L, base);
    int status = lua_pcall(L, nargs, 0, base);
    lua_remove(L, base);
    return status;
}

// ---- reading scripts and assets from the card

typedef struct { storage_file_t *f; char buf[512]; } reader_t;

static const char *reader(lua_State *L, void *ud, size_t *size) {
    (void)L;
    reader_t *r = ud;
    size_t n = storage_read(r->f, r->buf, sizeof r->buf);
    *size = n == (size_t)-1 ? 0 : n;
    return *size ? r->buf : NULL;
}

// Names are plain: letters, digits, '_', '-', '.', and '/' only inside a module path
static int plain_name(const char *s, int allow_slash) {
    if (!*s || strstr(s, "..") || s[0] == '.' || s[0] == '/') return 0;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
              *s == '_' || *s == '-' || *s == '.' || (allow_slash && *s == '/'))) return 0;
    return 1;
}

// Loads <root>/<rel> as a text chunk and leaves the function on the stack. LUA_ERRFILE if missing
static int load_script(lua_State *L, const char *rel) {
    char path[160];
    snprintf(path, sizeof path, "%s/%s", H.root, rel);
    storage_status_t st;
    reader_t r;
    r.f = storage_open(path, &st);
    if (!r.f) {
        lua_pushfstring(L, "cannot open %s (%s)", rel, storage_status_text(st));
        return LUA_ERRFILE;
    }
    char name[96];
    snprintf(name, sizeof name, "@%s", rel);
    int status = lua_load(L, reader, &r, name, "t");     // "t": source only, never precompiled code
    storage_close(r.f);
    return status;
}

// require("themes.default-blue") -> <root>/themes/default-blue.lua, loaded once
static int l_require(lua_State *L) {
    const char *mod = luaL_checkstring(L, 1);
    luaL_argcheck(L, plain_name(mod, 0), 1, "module names are plain: letters, digits, '_', '-' and dots");
    lua_getfield(L, LUA_REGISTRYINDEX, "pfb.loaded");
    lua_getfield(L, -1, mod);
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 1);

    char rel[96];
    snprintf(rel, sizeof rel, "%s.lua", mod);
    for (char *p = rel; *p; p++) if (*p == '.' && strcmp(p, ".lua")) *p = '/';
    int status = load_script(L, rel);
    if (status == LUA_ERRFILE) return luaL_error(L, "module '%s' not found: %s", mod, lua_tostring(L, -1));
    if (status != LUA_OK) return lua_error(L);
    lua_pushstring(L, mod);
    lua_call(L, 1, 1);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushboolean(L, 1); }
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, mod);
    return 1;
}

// assets.load("name") -> sprite from <root>/assets/name.bin. A missing or invalid file is an
// error, like in the simulator
static int l_assets_load(lua_State *L) {
    const char *name = luaL_checkstring(L, 1);
    luaL_argcheck(L, plain_name(name, 0) && !strchr(name, '.'), 1, "asset name must be a plain name");
    char path[160];
    snprintf(path, sizeof path, "%s/assets/%s.bin", H.root, name);
    storage_status_t st;
    storage_file_t *f = storage_open(path, &st);
    if (!f) return luaL_error(L, "asset not found: %s (%s)", name, storage_status_text(st));
    size_t len = storage_size(f);
    if (len > 160 * 1024) { storage_close(f); return luaL_error(L, "asset too big: %s", name); }
    uint8_t *data = lua_canvas_new_sprite(L, len);
    size_t got = 0, n;
    while (got < len && (n = storage_read(f, data + got, len - got)) != 0 && n != (size_t)-1) got += n;
    storage_close(f);
    if (got != len || !lua_canvas_init_sprite(L, -1, len)) return luaL_error(L, "not a PPF1 file: %s", name);
    return 1;
}

// ---- the other engine tables

static int l_time_ms(lua_State *L) { lua_pushinteger(L, (lua_Integer)to_ms_since_boot(get_absolute_time())); return 1; }

static int l_rgb565(lua_State *L) {
    int r = (int)luaL_checkinteger(L, 1), g = (int)luaL_checkinteger(L, 2), b = (int)luaL_checkinteger(L, 3);
    lua_pushinteger(L, ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    return 1;
}

// touch.poll() -> gesture, x, y, start_x, start_y, ms, duration (nothing when the queue is empty)
static int l_touch_poll(lua_State *L) {
    touch_event_t ev;
    if (!touch_poll(&ev)) return 0;
    lua_pushinteger(L, ev.gesture); lua_pushinteger(L, ev.x); lua_pushinteger(L, ev.y);
    lua_pushinteger(L, ev.start_x); lua_pushinteger(L, ev.start_y);
    lua_pushinteger(L, ev.ms); lua_pushinteger(L, ev.duration_ms);
    return 7;
}
static int l_touch_flush(lua_State *L) { (void)L; touch_flush(); return 0; }
static int l_touch_down(lua_State *L) { lua_pushboolean(L, touch_state()->down); return 1; }
static int l_touch_x(lua_State *L) { lua_pushinteger(L, touch_state()->x); return 1; }
static int l_touch_y(lua_State *L) { lua_pushinteger(L, touch_state()->y); return 1; }

static void open_touch(lua_State *L) {
    static const luaL_Reg funcs[] = {
        { "poll", l_touch_poll }, { "flush", l_touch_flush }, { "down", l_touch_down },
        { "x", l_touch_x }, { "y", l_touch_y }, { NULL, NULL }
    };
    static const struct { const char *name; int value; } consts[] = {
        { "TAP", TOUCH_GESTURE_TAP }, { "LONG_PRESS", TOUCH_GESTURE_LONG_PRESS },
        { "SWIPE_LEFT", TOUCH_GESTURE_SWIPE_LEFT }, { "SWIPE_RIGHT", TOUCH_GESTURE_SWIPE_RIGHT },
        { "SWIPE_UP", TOUCH_GESTURE_SWIPE_UP }, { "SWIPE_DOWN", TOUCH_GESTURE_SWIPE_DOWN },
    };
    luaL_newlib(L, funcs);
    for (size_t i = 0; i < sizeof consts / sizeof consts[0]; i++) {
        lua_pushinteger(L, consts[i].value);
        lua_setfield(L, -2, consts[i].name);
    }
    lua_setglobal(L, "touch");
}

// system.apps(): one entry per folder under games/. Names come from the folder name until
// manifest.yaml is read (tasks.md). No splash images yet: a splash is 60 KB and Lua's heap is 96
typedef struct { lua_State *L; int n; } apps_ctx_t;

static void add_app(const char *name, bool is_dir, void *user) {
    apps_ctx_t *c = user;
    if (!is_dir || !plain_name(name, 0) || c->n >= 32) return;
    lua_newtable(c->L);
    lua_pushstring(c->L, name);  lua_setfield(c->L, -2, "id");
    char title[40];
    snprintf(title, sizeof title, "%s", name);
    for (char *p = title; *p; p++) if (*p == '-' || *p == '_') *p = ' ';
    if (title[0] >= 'a' && title[0] <= 'z') title[0] -= 32;
    lua_pushstring(c->L, title); lua_setfield(c->L, -2, "name");
    lua_pushinteger(c->L, 1);    lua_setfield(c->L, -2, "version");
    lua_pushinteger(c->L, 1);    lua_setfield(c->L, -2, "api");
    lua_pushboolean(c->L, 1);    lua_setfield(c->L, -2, "can_start");
    lua_rawseti(c->L, -2, ++c->n);
}

static int l_system_apps(lua_State *L) {
    lua_newtable(L);
    apps_ctx_t c = { L, 0 };
    storage_list("games", add_app, &c);        // no games folder is fine: an empty list
    return 1;
}

static int l_system_launch(lua_State *L) {
    (void)luaL_checkstring(L, 1);
    lua_pushstring(L, "starting apps is not built into this firmware yet");
    return 1;                                  // returns only on failure, as the API says
}

static int l_system_last_error(lua_State *L) { (void)L; return 0; }

static void open_system(lua_State *L) {
    static const luaL_Reg funcs[] = {
        { "apps", l_system_apps }, { "launch", l_system_launch }, { "last_error", l_system_last_error }, { NULL, NULL }
    };
    luaL_newlib(L, funcs);
    lua_setglobal(L, "system");
    static const luaL_Reg tfuncs[] = { { "ms", l_time_ms }, { NULL, NULL } };
    luaL_newlib(L, tfuncs);
    lua_setglobal(L, "time");
    static const luaL_Reg afuncs[] = { { "load", l_assets_load }, { NULL, NULL } };
    luaL_newlib(L, afuncs);
    lua_setglobal(L, "assets");
    lua_pushcfunction(L, l_rgb565);
    lua_setglobal(L, "rgb565");
    lua_pushcfunction(L, l_require);
    lua_setglobal(L, "require");
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "pfb.loaded");
}

static void open_libs(lua_State *L) {
    static const luaL_Reg libs[] = {
        { LUA_GNAME, luaopen_base }, { LUA_TABLIBNAME, luaopen_table },
        { LUA_STRLIBNAME, luaopen_string }, { LUA_MATHLIBNAME, luaopen_math }, { NULL, NULL }
    };
    for (const luaL_Reg *l = libs; l->func; l++) { luaL_requiref(L, l->name, l->func, 1); lua_pop(L, 1); }
    // The base library can read any file on the card. Scripts get require and assets.load instead
    lua_pushnil(L); lua_setglobal(L, "dofile");
    lua_pushnil(L); lua_setglobal(L, "loadfile");
    luaopen_canvas(L);
    luaopen_input(L);
    open_touch(L);
    open_system(L);
}

// ---- the run loop

static fault_t fail(lua_State *L, int status, fault_t fault, char *msg, size_t n) {
    const char *m = lua_tostring(L, -1);
    snprintf(msg, n, "%s", status == LUA_ERRMEM ? "out of memory (Lua heap is full)" : m ? m : "unknown error");
    return fault;
}

static void set_target(lua_State *L, canvas_t *c) {
    lua_canvas_target(c);
    lua_getglobal(L, "canvas");
    lua_pushinteger(L, c->w); lua_setfield(L, -2, "width");
    lua_pushinteger(L, c->h); lua_setfield(L, -2, "height");
    lua_pop(L, 1);
}

fault_t lua_host_run(const char *root, canvas_t *full, canvas_t *half, char *msg, size_t msg_len) {
    snprintf(H.root, sizeof H.root, "%s", root);
    msg[0] = 0;
    heap_t heap = { 0, 0, LUA_HOST_HEAP_LIMIT };
    lua_State *L = lua_newstate(counting_alloc, &heap);
    if (!L) { snprintf(msg, msg_len, "could not create a Lua state"); return FAULT_LAUNCHER_CRASHED; }
    open_libs(L);
    lua_sethook(L, hook, LUA_MASKCOUNT, 2000);

    fault_t result;
    int status = load_script(L, "launcher.lua");
    if (status != LUA_OK) { result = fail(L, status, FAULT_LAUNCHER_LOAD, msg, msg_len); goto out; }
    if ((status = call(L, 0, LUA_HOST_INIT_MS)) != LUA_OK) { result = fail(L, status, FAULT_LAUNCHER_CRASHED, msg, msg_len); goto out; }

    lua_getglobal(L, "resolution");
    canvas_t *c = lua_isstring(L, -1) && !strcmp(lua_tostring(L, -1), "half") ? half : full;
    int scale = c == half ? 2 : 1;
    lua_pop(L, 1);
    set_target(L, c);

    lua_getglobal(L, "init");
    if ((status = call(L, 0, LUA_HOST_INIT_MS)) != LUA_OK) { result = fail(L, status, FAULT_LAUNCHER_CRASHED, msg, msg_len); goto out; }

    uint32_t last = to_ms_since_boot(get_absolute_time());
    int frames = 0;
    while (true) {
        input_update();
        touch_sample();
        touch_update();

        uint32_t now = to_ms_since_boot(get_absolute_time());
        lua_getglobal(L, "update");
        lua_pushinteger(L, now - last > 0 ? now - last : 1);
        last = now;
        if ((status = call(L, 1, LUA_HOST_FRAME_MS)) != LUA_OK) { result = fail(L, status, FAULT_LAUNCHER_CRASHED, msg, msg_len); break; }
        lua_getglobal(L, "draw");
        if ((status = call(L, 0, LUA_HOST_FRAME_MS)) != LUA_OK) { result = fail(L, status, FAULT_LAUNCHER_CRASHED, msg, msg_len); break; }

        display_blit(c, scale);
        heartbeat();
        if (++frames == LUA_HOST_STABLE_FRAMES) supervisor_boot_ok();
    }
out:
    printf("lua host: stopped (heap peak %u of %u bytes): %s\n", (unsigned)heap.peak, LUA_HOST_HEAP_LIMIT, msg);
    lua_close(L);
    return result;
}
