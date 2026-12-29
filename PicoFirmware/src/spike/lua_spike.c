// The Lua spike (doc/plans/lua.md, section 8). Measures what Lua costs on the board.
#include <stdio.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "display/display.h"
#include "interface/lua_canvas.h"
#include "spike/lua_spike.h"

extern int luaopen_input(lua_State *L);
extern const char bench_lua[];       // generated from bench.lua by CMakeLists.txt
extern const size_t bench_lua_len;

#define SPIKE_MS        10000
#define LUA_HEAP_LIMIT  (64 * 1024)  // the budget in lua.md, section 4

typedef struct { size_t used, peak; } heap_t;

// Counts the bytes Lua holds and refuses to go over the budget, so "out of memory" shows up
// in the spike instead of the whole board running out
static void *counting_alloc(void *ud, void *ptr, size_t osize, size_t nsize) {
    heap_t *h = ud;
    if (!ptr) osize = 0;             // for a new block, osize is a type tag
    if (nsize == 0) {
        free(ptr);
        h->used -= osize;
        return NULL;
    }
    if (h->used - osize + nsize > LUA_HEAP_LIMIT) return NULL;
    void *p = realloc(ptr, nsize);
    if (!p) return NULL;
    h->used += nsize - osize;
    if (h->used > h->peak) h->peak = h->used;
    return p;
}

static void open_libs(lua_State *L) {
    static const luaL_Reg libs[] = {
        { LUA_GNAME, luaopen_base }, { LUA_TABLIBNAME, luaopen_table },
        { LUA_STRLIBNAME, luaopen_string }, { LUA_MATHLIBNAME, luaopen_math },
        { NULL, NULL }
    };
    for (const luaL_Reg *l = libs; l->func; l++) {
        luaL_requiref(L, l->name, l->func, 1);
        lua_pop(L, 1);
    }
    luaopen_canvas(L);
    luaopen_input(L);
}

static int check(lua_State *L, int status, const char *what) {
    if (status != LUA_OK) {
        printf("spike: %s failed: %s\n", what, lua_tostring(L, -1));
        return 0;
    }
    return 1;
}

static void run_mode(const char *name, canvas_t *c, int scale) {
    heap_t heap = { 0, 0 };
    lua_State *L = lua_newstate(counting_alloc, &heap);
    if (!L) { printf("spike: could not create a Lua state\n"); return; }
    open_libs(L);
    size_t after_libs = heap.used;

    if (!check(L, luaL_loadbuffer(L, bench_lua, bench_lua_len, "bench.lua"), "load") ||
        !check(L, lua_pcall(L, 0, 0, 0), "run")) { lua_close(L); return; }
    size_t after_load = heap.used;

    lua_canvas_target(c);
    lua_getglobal(L, "init");
    lua_pushinteger(L, c->w);
    lua_pushinteger(L, c->h);
    if (!check(L, lua_pcall(L, 2, 0, 0), "init")) { lua_close(L); return; }

    uint64_t lua_us = 0, blit_us = 0, lua_max = 0, frame_max = 0;
    int frames = 0, window_frames = 0;
    float fps = 0;
    uint64_t start = time_us_64(), window_start = start;

    while (time_us_64() - start < (uint64_t)SPIKE_MS * 1000) {
        uint64_t t0 = time_us_64();
        lua_getglobal(L, "frame");
        lua_pushinteger(L, frames);
        lua_pushnumber(L, fps);
        if (!check(L, lua_pcall(L, 2, 0, 0), "frame")) break;
        uint64_t t1 = time_us_64();
        display_blit(c, scale);
        uint64_t t2 = time_us_64();

        lua_us += t1 - t0;
        blit_us += t2 - t1;
        if (t1 - t0 > lua_max) lua_max = t1 - t0;
        if (t2 - t0 > frame_max) frame_max = t2 - t0;
        frames++;
        window_frames++;
        if (t2 - window_start >= 500000) {
            fps = window_frames * 1e6f / (t2 - window_start);
            window_frames = 0;
            window_start = t2;
        }
    }

    uint64_t total = time_us_64() - start;
    if (frames) {
        printf("spike %s: %d frames, %.1f fps, avg %.1f ms/frame (longest %.1f ms)\n",
               name, frames, frames * 1e6f / total, total / 1000.0f / frames, frame_max / 1000.0f);
        printf("spike %s: frame() %.1f ms avg, %.1f ms longest (includes the C drawing it calls); blit %.1f ms avg; Lua share %.0f%%\n",
               name, lua_us / 1000.0f / frames, lua_max / 1000.0f, blit_us / 1000.0f / frames,
               100.0f * lua_us / total);
    }
    printf("spike %s: Lua heap %u bytes after libs, %u after the script, %u now, %u peak (limit %u)\n",
           name, (unsigned)after_libs, (unsigned)after_load, (unsigned)heap.used, (unsigned)heap.peak, LUA_HEAP_LIMIT);
    lua_close(L);
}

// Core 0's stack is 2 KB in a small scratch RAM bank, too little for Lua's parser, so the spike
// runs on core 1 with a stack of its own. The real launcher needs a bigger core 0 stack: that
// means a custom linker script (see doc/plans/lua.md, section 8)
static uint32_t spike_stack[16 * 1024 / 4];
static canvas_t *spike_half, *spike_full;
static volatile bool spike_done;

static void spike_main(void) {
    printf("spike: Lua %s, %s\n", LUA_VERSION, sizeof(lua_Integer) == 4 ? "32-bit numbers" : "64-bit numbers");
    run_mode("half-res (160x120, 2x)", spike_half, 2);
    run_mode("full-res (320x240, 1x)", spike_full, 1);
    printf("spike: done\n");
    spike_done = true;
    while (true) tight_loop_contents();
}

void lua_spike_run(canvas_t *half, canvas_t *full) {
    spike_half = half;
    spike_full = full;
    multicore_launch_core1_with_stack(spike_main, spike_stack, sizeof spike_stack);
    while (!spike_done) sleep_ms(100);
    multicore_reset_core1();
}
