"""The simulator's shape functions must draw the same pixels as PicoFirmware/src/display/canvas.c.
The expected counts are the ones checked in PicoFirmware/tests/test_canvas.c."""
import os
import sys
import unittest
from pathlib import Path

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "simulator"))

try:
    from picodisplay import Display, Sprite
except ImportError:  # pygame not installed
    Display = None


@unittest.skipIf(Display is None, "pygame not available")
class SimulatorDrawTest(unittest.TestCase):
    def setUp(self):
        self.d = Display(width=160)
        self.d.canvas.fill((0, 0, 0))

    def tearDown(self):
        self.d.close()

    def lit(self):
        return sum(self.d.get_pixel(x, y) != 0 for x in range(self.d.w) for y in range(self.d.h))

    def test_pixel_bounds(self):
        self.d.set_pixel(3, 4, 7 << 3)
        self.assertEqual(self.d.get_pixel(3, 4), 7 << 3)
        self.d.set_pixel(-1, 0, 0xFFFF)
        self.d.set_pixel(self.d.w, 0, 0xFFFF)
        self.assertEqual((self.lit(), self.d.get_pixel(-5, 99)), (1, 0))

    def test_lines(self):
        self.d.line(0, 0, 9, 0, 0xFFFF)
        self.assertEqual(self.lit(), 10)
        self.d.canvas.fill((0, 0, 0))
        self.d.line(2, 2, 10, 10, 0xFFFF)
        self.assertEqual(self.lit(), 9)
        self.d.canvas.fill((0, 0, 0))
        self.d.line(-50, -50, 500, 500, 0xFFFF)  # clipped, must not raise
        self.assertEqual(self.lit(), self.d.h)

    def test_circles(self):
        self.d.circle(16, 12, 5, 0xFFFF)
        for x, y in ((21, 12), (11, 12), (16, 7), (16, 17)):
            self.assertTrue(self.d.get_pixel(x, y))
        self.assertFalse(self.d.get_pixel(16, 12))
        self.d.canvas.fill((0, 0, 0))
        self.d.fill_circle(16, 12, 5, 0xFFFF)
        self.assertTrue(self.d.get_pixel(16, 12) and self.d.get_pixel(21, 12))
        self.assertFalse(self.d.get_pixel(22, 12))

    # Same 2x1 images and expectations as PicoFirmware/tests/test_sprite.c
    BE = b"PPF1" + bytes([2, 0, 1, 0, 1, 1, 0x1F, 0xF8, 0xF8, 0x00, 0xF8, 0x1F])
    LE = b"PPF1" + bytes([2, 0, 1, 0, 1, 1, 0x1F, 0xF8, 0x00, 0xF8, 0x1F, 0xF8])

    def test_sprite_rejects_bad_buffers(self):
        self.assertIsNone(Sprite.from_bin(self.BE[:10], True))
        self.assertIsNone(Sprite.from_bin(self.BE[:-1], True))
        self.assertIsNone(Sprite.from_bin(b"X" + self.BE[1:], True))
        s = Sprite.from_bin(self.BE, True)
        self.assertEqual((s.w, s.h, s.keyed, s.key), (2, 1, True, 0xF81F))

    def test_sprite_replace_and_overlay(self):
        s = Sprite.from_bin(self.BE, True)
        self.d.fill_rect(0, 0, 4, 2, 0x1234 & 0xFFFF)
        under = self.d.get_pixel(1, 1)
        self.d.draw_sprite(s, 1, 1, overlay=False)
        self.assertEqual((self.d.get_pixel(1, 1), self.d.get_pixel(2, 1)), (0xF800, 0xF81F))
        self.d.fill_rect(0, 0, 4, 2, 0x1234 & 0xFFFF)
        self.d.draw_sprite(s, 1, 1, overlay=True)
        self.assertEqual((self.d.get_pixel(1, 1), self.d.get_pixel(2, 1)), (0xF800, under))

    def test_sprite_little_endian_and_clipping(self):
        s = Sprite.from_bin(self.LE, False)
        self.d.fill_rect(0, 0, 4, 2, 0x1234 & 0xFFFF)
        under = self.d.get_pixel(1, 0)
        self.d.draw_sprite(s, 0, 0, overlay=True)
        self.assertEqual((self.d.get_pixel(0, 0), self.d.get_pixel(1, 0)), (0xF800, under))
        self.d.draw_sprite(s, -1, 0)  # half off the left edge
        self.assertEqual(self.d.get_pixel(0, 0), 0xF81F)
        self.d.draw_sprite(s, self.d.w - 1, self.d.h - 1)
        self.assertEqual(self.d.get_pixel(self.d.w - 1, self.d.h - 1), 0xF800)
        self.d.draw_sprite(s, 999, 999)  # wholly outside, must not raise
        self.d.draw_sprite(s, -999, -999)

    def test_fonts(self):
        dims = {k: (f.width, f.height) for k, f in self.d._fonts.items()}
        self.assertEqual(dims, {"5x7": (6, 8), "8": (5, 8), "16": (11, 16), "20": (14, 20), "24": (17, 24)})
        for font in dims:  # every font draws something and stays inside its cell
            self.d.canvas.fill((0, 0, 0))
            self.d.text(10, 10, "A", 1, 0xFFFF, font=font)
            w, h = dims[font]
            self.assertGreater(self.lit(), 0)
            self.assertFalse(self.d.get_pixel(10 + w, 10) or self.d.get_pixel(10, 10 + h))

    def test_proportional_fonts(self):
        d = self.d
        self.assertLess(d.text_size("iii", "inter24")[0], d.text_size("HHH", "inter24")[0])
        self.assertEqual(d.text_size("ab", "16")[0], 22)               # monospaced: 2 * 11
        for font in ("inter16", "inter24"):
            d.canvas.fill((0, 0, 0))
            w, h = d.text_size("Hi", font)
            d.text(10, 10, "Hi", 1, 0xFFFF, font=font)
            self.assertGreater(self.lit(), 20)
            for x in range(0, 120):                                       # nothing outside the line box
                for y in range(0, 60):
                    if not (10 <= x < 10 + w and 10 <= y < 10 + h):
                        self.assertFalse(d.get_pixel(x, y), (font, x, y))

    def test_round_shapes_match_the_c_tests(self):
        d = self.d
        d.fill_round_rect(2, 2, 20, 12, 4, 0xFFFF)
        for x, y in ((2, 2), (21, 2), (2, 13), (21, 13)):
            self.assertFalse(d.get_pixel(x, y))              # corners cut
        for x, y in ((6, 2), (2, 6), (11, 7), (21, 6), (15, 13)):
            self.assertTrue(d.get_pixel(x, y))
        d.canvas.fill((0, 0, 0))
        d.round_rect(2, 2, 20, 12, 4, 0xFFFF)
        for x, y in ((11, 2), (11, 13), (2, 8), (21, 8)):
            self.assertTrue(d.get_pixel(x, y))
        self.assertFalse(d.get_pixel(11, 8) or d.get_pixel(2, 2))
        d.canvas.fill((40, 40, 40))
        before = d.get_pixel(12, 10)
        d.round_corners(4, 4, 16, 12, 4, 0xFFFF)
        self.assertEqual((d.get_pixel(12, 10), d.get_pixel(8, 4), d.get_pixel(3, 3)), (before,) * 3)
        self.assertEqual((d.get_pixel(4, 4), d.get_pixel(19, 15)), (0xFFFF, 0xFFFF))
        d.round_rect(1, 1, 2, 2, 3, 1)                       # degenerate sizes must not raise
        d.round_rect(1, 1, 0, 5, 3, 1)
        d.fill_round_rect(-10, -10, 500, 500, 8, 1)

    def test_scaled_sprite(self):
        from picodisplay import Sprite
        data = b"PPF1" + bytes([2, 0, 1, 0, 1, 1, 0x1F, 0xF8]) + bytes([0xF8, 0x00, 0xF8, 0x1F])  # red, key
        sprite = Sprite.from_bin(data, True)
        self.d.canvas.fill((0, 0, 255))
        blue = self.d.get_pixel(0, 0)
        self.d.draw_sprite_scaled(sprite, 0, 0, 4, 2, overlay=True)
        self.assertEqual([self.d.get_pixel(x, 0) for x in range(4)], [0xF800, 0xF800, blue, blue])
        self.d.draw_sprite_scaled(sprite, 0, 0, 4, 2, overlay=False)
        self.assertEqual(self.d.get_pixel(2, 1), 0xF81F)     # replace writes the key too
        self.d.draw_sprite_scaled(sprite, 0, 0, 0, 5)        # nothing to draw


if __name__ == "__main__":
    unittest.main()
