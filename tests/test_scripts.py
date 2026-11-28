"""Checks for the asset tools. Run: python3 -m unittest discover tests  (needs Pillow)"""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
from convert_png_to_bin import COLOUR_KEY, convert  # noqa: E402


class ConvertTest(unittest.TestCase):
    def convert_pixels(self, pixels, big_endian=True):
        img = Image.new("RGBA", (len(pixels), 1))
        img.putdata(pixels)
        with tempfile.TemporaryDirectory() as tmp:
            png, out = Path(tmp, "a.png"), Path(tmp, "a.bin")
            img.save(png)
            convert(png, out, big_endian)
            return out.read_bytes()

    def test_header_and_pixels(self):
        data = self.convert_pixels([(255, 0, 0, 255), (0, 0, 255, 255)])
        self.assertEqual(data[:12], b"PPF1" + struct.pack("<HHBBH", 2, 1, 0, 1, COLOUR_KEY))
        self.assertEqual(data[12:], b"\xF8\x00\x00\x1F")  # red, blue, big-endian

    def test_transparent_pixel_uses_key_and_flags_format(self):
        data = self.convert_pixels([(10, 10, 10, 0), (255, 255, 255, 255)])
        self.assertEqual(data[8], 1)
        self.assertEqual(data[12:14], struct.pack(">H", COLOUR_KEY))

    def test_opaque_magenta_is_nudged_off_the_key(self):
        data = self.convert_pixels([(255, 0, 255, 255)])
        self.assertEqual(data[8], 0)
        self.assertEqual(data[12:], struct.pack(">H", COLOUR_KEY ^ 1))


class BoxTest(unittest.TestCase):
    def test_resized_box_stays_inside_image(self):
        try:
            from resize_png_to_screen import resized_box
        except ImportError:  # tkinter missing
            self.skipTest("tkinter not available")
        x0, y0, x1, y1 = resized_box((10, 10), (5000, 5000), 4 / 3, 200, 150, 24)
        self.assertTrue(0 <= x0 < x1 <= 200 and 0 <= y0 < y1 <= 150)


if __name__ == "__main__":
    unittest.main()
