"""Runs a Lua screen (default: the launcher) in the pygame simulator, through Lupa.

    python simulator/luahost.py                       # open the launcher in a window
    python simulator/luahost.py --script "10:right 30:down" --frames 60 --shot out.png

Plan: doc/plans/lua.md section 6. This is a first version, enough to run the launcher: it provides
the `canvas`, `input`, `touch`, `system`, `time` tables and `rgb565`, and loads themes with
`require`. It does not start apps, reload on save, or use the real input libraries yet (the input
and touch classes here are small stand-ins for picoinput.py and the touch mirror, which are not
written).

Keys: arrows = the stick (the four direction buttons, and `input.joy_x()` / `joy_y()` at +/-1.0), Z or Enter = A, X = B, W = connect or disconnect Wi-Fi (starts disconnected). Mouse: click = tap, drag = swipe. The clock shows this computer's time.

--script runs scripted input with no window, one `frame:action` per entry. Actions: left, right,
up, down, a, b, `tap=x,y`, `swipe=x0,y0,x1,y1`, `wifi=1` or `wifi=0`, `clock=H,M`, `noclock`. --shot saves the last frame as a png.
"""
import argparse
import collections
import os
import sys
import time
from pathlib import Path

# The firmware runs Lua 5.4 (doc/plans/lua.md section 4), so test against the same version
from lupa import lua54 as lupa

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))

LAUNCHER = ROOT / "PicoFirmware/src/launcher/launcher.lua"
LUA_DIR = LAUNCHER.parent   # require("themes.x") finds themes/x.lua next to launcher.lua
APPS_DIR = ROOT / "apps"

# Same numbers as button_t in input.h (MENU is left out: it belongs to the engine)
BTN = {"A": 0, "B": 1, "JOY_SW": 3, "UP": 4, "DOWN": 5, "LEFT": 6, "RIGHT": 7}
HOLD_MS = 500

# Same order as touch_gesture_t in touch-input.md
TOUCH = {"NONE": 0, "TAP": 1, "LONG_PRESS": 2,
         "SWIPE_LEFT": 3, "SWIPE_RIGHT": 4, "SWIPE_UP": 5, "SWIPE_DOWN": 6}
TAP_SLOP = 12       # px a finger may move and still be a tap
SWIPE_MIN = 30      # px it must move to be a swipe
QUEUE_DEPTH = 16


def _int(v):
    """What luaL_checkinteger does: a float is fine only if it has a whole value."""
    if isinstance(v, float):
        if v != int(v):
            raise ValueError(f"number has no integer representation: {v}")
        return int(v)
    return v


def _ints(fn, n):
    """Wraps fn so its first n arguments are checked like the C binding will check them."""
    def call(*args):
        return fn(*[_int(a) for a in args[:n]], *args[n:])
    return call


class KeyInput:
    """Stand-in for the input library (input.h) with the logic reduced to edges and hold."""

    def __init__(self):
        self.down_now = set()
        self.state = {b: dict(down=False, pressed=False, released=False, held=False,
                              hold_started=False, since=0) for b in BTN.values()}

    def update(self, down, ms):
        for b, s in self.state.items():
            now = b in down
            s["pressed"], s["released"], s["hold_started"] = now and not s["down"], s["down"] and not now, False
            if s["pressed"]:
                s["since"], s["held"] = ms, False
            if not now:
                s["held"] = False
            elif not s["held"] and ms - s["since"] >= HOLD_MS:
                s["held"] = s["hold_started"] = True
            s["down"] = now

    def register(self, lua):
        g = lua.globals()
        g.BTN = lua.table_from(BTN)
        field = lambda name: (lambda b: self.state[_int(b)][name])
        g.input = lua.table_from({
            **{name: field(name) for name in ("down", "pressed", "released", "held", "hold_started")},
            # The arrow keys act as a stick pushed fully over: +/-1.0, no smoothing. Right and up are +1.0
            "joy_x": lambda: float(self.state[BTN["RIGHT"]]["down"] - self.state[BTN["LEFT"]]["down"]),
            "joy_y": lambda: float(self.state[BTN["UP"]]["down"] - self.state[BTN["DOWN"]]["down"]),
        })


class MouseTouch:
    """Stand-in for the touch library: turns a press and release into a tap or a swipe and queues it."""

    def __init__(self):
        self.queue = collections.deque(maxlen=QUEUE_DEPTH)
        self.start = None
        self.pos = (0, 0)

    def begin(self, pos, ms):
        self.start, self.pos, self.t0 = pos, pos, ms

    def move(self, pos):
        self.pos = pos

    def end(self, pos, ms):
        if self.start is None:
            return
        (sx, sy), (x, y) = self.start, pos
        dx, dy = x - sx, y - sy
        if max(abs(dx), abs(dy)) <= TAP_SLOP:
            g = TOUCH["TAP"]
        elif max(abs(dx), abs(dy)) >= SWIPE_MIN:
            if abs(dx) >= abs(dy):
                g = TOUCH["SWIPE_LEFT"] if dx < 0 else TOUCH["SWIPE_RIGHT"]
            else:
                g = TOUCH["SWIPE_UP"] if dy < 0 else TOUCH["SWIPE_DOWN"]
        else:
            g = TOUCH["NONE"]
        if g:
            self.queue.append((g, x, y, sx, sy, ms, 0))
        self.start = None

    def register(self, lua):
        lua.globals().touch = lua.table_from({
            **TOUCH,
            "poll": lambda: self.queue.popleft() if self.queue else None,  # values, nothing when empty
            "flush": self.queue.clear,
            "down": lambda: self.start is not None,
            "x": lambda: self.pos[0],
            "y": lambda: self.pos[1],
        })


def list_apps():
    """The built-in Debug app plus a folder per app in apps/. Names come from the folder until
    manifest.yaml is read (doc/spec/lua-app-package.md). The splash is assets/splash.bin if present."""
    from picodisplay import Sprite
    apps = [dict(id="debug", name="Debug", version=1, api=1, can_start=True, splash=None)]
    for d in sorted(p for p in APPS_DIR.iterdir() if p.is_dir()) if APPS_DIR.is_dir() else []:
        splash_file = d / "assets/splash.bin"
        splash = Sprite.load(splash_file) if splash_file.is_file() else None
        apps.append(dict(id=d.name, name=d.name.replace("-", " ").title(), version=1, api=1,
                         can_start=True, splash=splash))
    return apps


class Host:
    def __init__(self, display, lua_file=LAUNCHER, clock=None):
        self.display = display
        self.clock = clock
        self.wifi = False                      # tests and scripts flip these two
        self.wall = lambda: time.localtime()[3:5]    # (hour, minute), or None for "clock not set"
        # Open only what the board opens (doc/spec/lua-app-package.md, section 4): lupa also gives
        # scripts io, os, debug, file loading and Python itself (python.eval), so close those
        self.lua = lupa.LuaRuntime(unpack_returned_tuples=True, register_eval=False, register_builtins=False)
        self.lua.execute("io = nil; os = nil; debug = nil; dofile = nil; loadfile = nil; python = nil")
        self.keys = KeyInput()
        self.touch = MouseTouch()
        self._register(Path(lua_file))

    def ms(self):
        return self.clock()

    def _register(self, lua_file):
        lua, d = self.lua, self.display
        lua.execute(f"package.path = {str(LUA_DIR / '?.lua')!r}")
        g = lua.globals()
        g.rgb565 = lambda r, gr, b: __import__("picodisplay").rgb565(_int(r), _int(gr), _int(b))

        def text(x, y, s, scale, fg, bg=None, font="5x7"):
            if font not in d._fonts and font not in d._prop_fonts:
                raise ValueError(f"unknown font {font!r}, use one of {sorted(d._fonts) + sorted(d._prop_fonts)}")
            d.text(_int(x), _int(y), s, _int(scale), _int(fg), None if bg is None else _int(bg), font)

        def font_size(font="5x7"):
            if font not in d._fonts:
                raise ValueError(f"unknown font {font!r}, use one of {sorted(d._fonts)}")
            return d.font_size(font)               # two values: advance, height

        shapes = {
            "fill_rect": (d.fill_rect, 4), "rect_outline": (d.rect_outline, 4),
            "round_rect": (d.round_rect, 5), "fill_round_rect": (d.fill_round_rect, 5),
            "round_corners": (d.round_corners, 5), "circle": (d.circle, 3),
            "fill_circle": (d.fill_circle, 3), "line": (d.line, 4), "set_pixel": (d.set_pixel, 2),
            "hline": (d.hline, 3), "vline": (d.vline, 3),
        }
        canvas = {name: _ints(fn, n + 1) for name, (fn, n) in shapes.items()}  # + the colour
        canvas["text"] = text
        canvas["font_size"] = font_size

        def text_size(s, font="5x7", scale=1):
            if font not in d._fonts and font not in d._prop_fonts:
                raise ValueError(f"unknown font {font!r}")
            return d.text_size(s, font, _int(scale))               # two values: width, height

        canvas["text_size"] = text_size
        canvas["draw_sprite"] = lambda s, x, y, overlay=False: d.draw_sprite(s, _int(x), _int(y), bool(overlay))
        canvas["draw_sprite_scaled"] = lambda s, x, y, w, h, overlay=False: d.draw_sprite_scaled(
            s, _int(x), _int(y), _int(w), _int(h), bool(overlay))
        canvas["draw_sprite_tinted"] = lambda s, x, y, color: d.draw_sprite_tinted(s, _int(x), _int(y), _int(color))
        canvas["width"], canvas["height"] = d.w, d.h
        g.canvas = lua.table_from(canvas)

        # assets.load("name") reads <script folder>/assets/name.bin, and only there (spec: an app
        # stays inside its own folder). A missing file is an error, like on the board
        from picodisplay import Sprite
        assets_dir = lua_file.parent / "assets"

        def load_asset(name):
            if not name or "/" in name or "\\" in name or ".." in name:
                raise ValueError(f"asset name must be a plain name: {name!r}")
            sprite = Sprite.load(assets_dir / f"{name}.bin") if (assets_dir / f"{name}.bin").is_file() else None
            if sprite is None:
                raise ValueError(f"asset not found or not a PPF1 file: {name}")
            return sprite

        g.assets = lua.table_from({"load": load_asset})
        g.time = lua.table_from({"ms": self.ms, "clock": lambda: self.wall()})   # hour, minute, or nothing
        g.system = lua.table_from({
            "apps": lambda: lua.table_from(list_apps(), recursive=True),
            # Returns only on failure, as on the board. The simulator cannot start apps yet
            "launch": lambda app_id: "the simulator cannot start apps yet",
            "last_error": lambda: None,
            "wifi": lambda: self.wifi,
        })
        self.keys.register(lua)
        self.touch.register(lua)

        load = lua.eval("function(src, name) local f, e = load(src, '@' .. name); "
                        "if not f then error(e) end; return f() end")
        load(lua_file.read_text(), lua_file.name)
        # The window is opened before the script runs, so it cannot change size to match: refuse a
        # mismatch instead of quietly running at the wrong resolution
        wanted = 160 if g.resolution == "half" else 320
        if wanted != d.w:
            raise ValueError(f"{lua_file.name} sets resolution = {g.resolution!r} ({wanted} wide) "
                             f"but the simulator window is {d.w} wide")
        self.init, self.update, self.draw = g.init, g.update, g.draw
        if self.init:
            self.init()


def parse_script(text):
    """'10:right 30:tap=160,205' -> {frame: [(action, args)]}"""
    out = collections.defaultdict(list)
    for item in text.split():
        frame, action = item.split(":", 1)
        name, _, args = action.partition("=")
        out[int(frame)].append((name, [int(v) for v in args.split(",")] if args else []))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("lua", nargs="?", type=Path, default=LAUNCHER)
    parser.add_argument("--script", help="scripted input, no window (see the module docs)")
    parser.add_argument("--frames", type=int, default=60, help="frames to run with --script")
    parser.add_argument("--shot", type=Path, help="save the last frame as a png (with --script)")
    args = parser.parse_args()

    headless = args.script is not None
    if headless:
        os.environ["SDL_VIDEODRIVER"] = "dummy"
    import pygame
    from picodisplay import Display

    display = Display(width=320, title="Pico launcher")
    frame = 0
    step_ms = 33
    host = Host(display, args.lua,
                clock=(lambda: frame * step_ms) if headless else (lambda: pygame.time.get_ticks()))
    script = parse_script(args.script) if headless else {}
    key_map = {pygame.K_LEFT: BTN["LEFT"], pygame.K_RIGHT: BTN["RIGHT"], pygame.K_UP: BTN["UP"],
               pygame.K_DOWN: BTN["DOWN"], pygame.K_z: BTN["A"], pygame.K_RETURN: BTN["A"],
               pygame.K_x: BTN["B"]}
    scripted_until = {}          # button -> last frame it stays down
    last_ms = host.ms()

    while True:
        down = {b for k, b in key_map.items() if pygame.key.get_pressed()[k]} if not headless else set()
        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                return
            pos = display.to_canvas(event.pos) if hasattr(event, "pos") else None
            if event.type == pygame.MOUSEBUTTONDOWN and pos:
                host.touch.begin(pos, host.ms())
            elif event.type == pygame.MOUSEMOTION and pos:
                host.touch.move(pos)
            elif event.type == pygame.MOUSEBUTTONUP and pos:
                host.touch.end(pos, host.ms())
            elif event.type == pygame.KEYDOWN and event.key == pygame.K_w:
                host.wifi = not host.wifi           # W: connect or disconnect Wi-Fi

        for name, a in script.get(frame, []):
            if name == "tap":
                host.touch.begin(tuple(a), host.ms()); host.touch.end(tuple(a), host.ms())
            elif name == "swipe":
                host.touch.begin((a[0], a[1]), host.ms()); host.touch.end((a[2], a[3]), host.ms())
            elif name == "wifi":                   # wifi=1 connected, wifi=0 not
                host.wifi = bool(a[0])
            elif name == "clock":                  # clock=9,5 sets the time, clock=0,0 is midnight
                host.wall = lambda a=tuple(a): a
            elif name == "noclock":                # the clock is not set: shows --:--
                host.wall = lambda: None
            else:
                scripted_until[BTN[name.upper()]] = frame + 1       # down for two frames
        down |= {b for b, last in scripted_until.items() if frame <= last}

        now = host.ms()
        host.keys.update(down, now)
        host.update(max(1, now - last_ms))
        last_ms = now
        host.draw()
        if headless:
            frame += 1
            if frame >= args.frames:
                if args.shot:
                    pygame.image.save(display.canvas, str(args.shot))
                return
        else:
            display.show(30)


if __name__ == "__main__":
    main()
