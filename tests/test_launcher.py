"""The launcher runs in the simulator and reacts to the stick and to touch, and every theme file
defines the same colour names. Needs pygame and lupa (pip install --group simulator)."""
import contextlib
import io
import os
import sys
import unittest
from pathlib import Path

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "simulator"))

try:
    from lupa import lua54 as lupa
    from luahost import BTN, TOUCH, Host
    from picodisplay import Display
except ImportError:  # pygame or lupa not installed
    lupa = None

THEMES = ROOT / "PicoFirmware/src/launcher/themes"


def load_theme(path):
    """A theme file as a dict of names to RGB565 values"""
    lua = lupa.LuaRuntime()
    lua.execute("function rgb565(r, g, b) return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3) end")
    return dict(lua.eval(f"dofile({str(path)!r})").items())


THEME = load_theme(THEMES / "default-blue.lua") if lupa else {}    # what the launcher draws with


def setUpModule():
    """The launcher loads its icons and the apps their splash images from .bin files, which are
    gitignored, so a fresh checkout has none. Build them, as a developer would with build_assets.py"""
    if lupa is None:
        return
    sys.path.insert(0, str(ROOT / "scripts"))
    from build_assets import APPS_DIR, BUILTIN_DIRS, art_folder, build_app
    folders = [d for d in [*sorted(APPS_DIR.iterdir()), *BUILTIN_DIRS.values()] if art_folder(d)]
    with contextlib.redirect_stdout(io.StringIO()):
        for d in folders:
            build_app(d, True, None)


@unittest.skipIf(lupa is None, "pygame or lupa not available")
class LauncherTest(unittest.TestCase):
    def setUp(self):
        self.display = Display(width=320)
        self.now = 0
        self.host = Host(self.display, clock=lambda: self.now)
        self.settle()

    def tearDown(self):
        self.display.close()

    def frame(self, down=()):
        self.now += 33
        self.host.keys.update({BTN[b] for b in down}, self.now)
        self.host.update(33)
        self.host.draw()

    def settle(self, frames=40):
        for _ in range(frames):
            self.frame()

    def press(self, button):
        self.frame([button])
        self.frame([button])
        self.settle()

    def centre_is_card(self):
        # The middle of the selected card: the flat card colour for an app with no splash
        return self.display.get_pixel(160, 60) == THEME["card"]

    def test_launcher_runs_at_full_resolution(self):
        g = self.host.lua.globals()
        self.assertEqual((g.resolution, g.canvas.width, g.canvas.height), ("full", 320, 240))

    def test_starts_on_the_first_real_app_and_left_selects_debug(self):
        self.assertFalse(self.centre_is_card())      # Konpira has a splash image
        self.press("LEFT")
        self.assertTrue(self.centre_is_card())       # Debug has none
        self.press("RIGHT")
        self.assertFalse(self.centre_is_card())

    def picture(self):
        import pygame
        return pygame.image.tostring(self.display.canvas, "RGB")

    def test_down_moves_focus_to_the_bar_and_up_returns(self):
        # Whatever the selector looks like, moving focus changes the picture and moving back
        # restores it exactly
        cards = self.picture()
        self.press("DOWN")
        self.assertNotEqual(self.picture(), cards)
        self.press("UP")
        self.assertEqual(self.picture(), cards)

    def test_round_button_overflows_the_bar(self):
        accent = THEME["accent"]
        self.assertEqual(self.display.get_pixel(160, 182), accent)   # above the bar (bar top is 185)
        self.assertEqual(self.display.get_pixel(160, 228), accent)   # below it (bar bottom is 224)

    def test_bar_has_a_shadow_that_fades_out(self):
        near, far = self.display.get_pixel(110, 226), self.display.get_pixel(110, 234)
        self.assertEqual(self.display.get_pixel(110, 205), THEME["bar"])
        self.assertLess(near, far)                                   # darker close to the bar (greys: bigger = lighter)
        self.assertLess(far, THEME["background"])                    # and still not the background
        self.assertEqual(self.display.get_pixel(110, 239), THEME["background"])   # gone by the screen edge

    def test_title_on_a_splash_image_is_light(self):
        # Konpira-style cards have art behind the title. Dark text on dark art was unreadable
        light, dark = THEME["text_on_art"], THEME["text_on_art_shadow"]
        box = [self.display.get_pixel(x, y) for x in range(52, 140) for y in range(124, 152)]
        self.assertGreater(box.count(light), box.count(dark))

    def corner(self, x0, x1):
        return [self.display.get_pixel(x, y) for x in range(x0, x1) for y in range(0, 24)]

    def test_top_right_shows_wifi_state_and_the_time(self):
        icon, clock = (292, 316), (230, 288)         # the icon, and the text left of it
        self.host.wall = lambda: (9, 5)
        self.host.wifi = False
        self.frame()
        off_icon, nine_five = self.corner(*icon), self.corner(*clock)
        self.host.wifi = True
        self.frame()
        self.assertNotEqual(self.corner(*icon), off_icon)           # connected looks different
        self.assertEqual(self.corner(*clock), nine_five)            # and the time did not move
        self.host.wall = lambda: (10, 6)
        self.frame()
        self.assertNotEqual(self.corner(*clock), nine_five)
        self.host.wall = lambda: None                                # clock not set: "--:--"
        self.frame()
        self.assertNotEqual(self.corner(*clock), nine_five)
        self.assertTrue(any(p != THEME["background"] for p in self.corner(*clock)))

    def test_scripts_get_only_the_libraries_the_board_has(self):
        for name in ("io", "os", "debug", "dofile", "loadfile", "python"):
            self.assertIsNone(self.host.lua.globals()[name], name)
        for name in ("string", "table", "math", "coroutine", "require"):
            self.assertIsNotNone(self.host.lua.globals()[name], name)

    def test_swipe_and_tap(self):
        self.host.touch.begin((100, 100), self.now)
        self.host.touch.end((200, 100), self.now)                    # swipe right: previous card
        self.settle()
        self.assertTrue(self.centre_is_card())
        self.host.touch.begin((290, 100), self.now)                  # tap the peeking card: next
        self.host.touch.end((290, 100), self.now)
        self.settle()
        self.assertFalse(self.centre_is_card())

    def test_launch_failure_shows_a_banner(self):
        self.press("A")                                              # the simulator cannot start apps
        self.frame()
        self.assertEqual(self.display.get_pixel(20, 10), THEME["status_error"])

    def test_banner_has_room_for_the_explanation_and_b_closes_it(self):
        error = THEME["status_error"]
        self.press("A")
        self.frame()
        self.assertEqual(self.display.get_pixel(300, 38), error)     # headline plus a detail line
        self.press("B")
        self.frame()
        self.assertNotEqual(self.display.get_pixel(300, 38), error)

    def test_float_coordinates_are_rejected_like_the_board_would(self):
        with self.assertRaises(ValueError):
            self.host.lua.execute("canvas.fill_rect(0.5, 0, 4, 4, 0)")


@unittest.skipIf(lupa is None, "pygame or lupa not available")
class ThemeTest(unittest.TestCase):
    def test_every_theme_has_the_same_keys_as_the_default(self):
        default = THEME
        files = sorted(THEMES.glob("*.lua"))
        self.assertGreaterEqual(len(files), 2)
        for path in files:
            theme = load_theme(path)
            self.assertEqual(set(theme), set(default), path.name)
            for key, value in theme.items():
                if key != "name":
                    self.assertTrue(0 <= value <= 0xFFFF, f"{path.name}: {key}")


if __name__ == "__main__":
    unittest.main()
