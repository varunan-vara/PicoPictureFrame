"""Checks for the asset tools. Run: python3 -m unittest discover tests  (needs Pillow)"""
import argparse
import struct
import sys
import tempfile
import unittest
from unittest import mock
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
from build_assets import build_app  # noqa: E402
from package_launcher import package  # noqa: E402
from font_to_c import convert as font_convert, pack, render_glyph  # noqa: E402
from convert_png_to_bin import COLOUR_KEY, convert, convert_folder, default_out_dir  # noqa: E402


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


class FolderTest(unittest.TestCase):
    def test_little_endian_pixels(self):
        self.assertEqual(ConvertTest.convert_pixels(self, [(255, 0, 0, 255)], big_endian=False)[12:], b"\x00\xF8")

    def test_default_out_dir(self):
        self.assertEqual(default_out_dir(Path("/x/app/art")), Path("/x/app/assets"))
        self.assertEqual(default_out_dir(Path("/x/menu/icons")), Path("/x/menu/assets"))
        self.assertEqual(default_out_dir(Path("/x/pics")), Path("/x/pics"))

    def test_empty_folder_is_skipped_not_fatal(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(convert_folder(Path(tmp), Path(tmp, "out"), True), 0)

    def test_build_app_converts_and_replaces_sd_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            app, sd = Path(tmp, "game"), Path(tmp, "sd")
            (app / "art").mkdir(parents=True)
            sd.joinpath("game").mkdir(parents=True)
            sd.joinpath("game", "stale.bin").write_bytes(b"x")
            Image.new("RGB", (2, 2), (255, 0, 0)).save(app / "art" / "a.png")
            build_app(app, True, sd)
            self.assertTrue((app / "assets" / "a.bin").is_file())
            self.assertEqual([f.name for f in (sd / "game").iterdir()], ["a.bin"])

    def test_build_app_reads_an_icons_folder(self):
        with tempfile.TemporaryDirectory() as tmp:
            menu = Path(tmp, "launcher")
            (menu / "icons").mkdir(parents=True)
            Image.new("RGBA", (2, 2), (0, 0, 0, 0)).save(menu / "icons" / "power.png")
            build_app(menu, True, None)
            self.assertTrue((menu / "assets" / "power.bin").is_file())


class BoxTest(unittest.TestCase):
    def test_resized_box_stays_inside_image(self):
        try:
            from resize_png_to_screen import resized_box
        except ImportError:  # tkinter missing
            self.skipTest("tkinter not available")
        x0, y0, x1, y1 = resized_box((10, 10), (5000, 5000), 4 / 3, 200, 150, 24)
        self.assertTrue(0 <= x0 < x1 <= 200 and 0 <= y0 < y1 <= 150)


class ResizeTest(unittest.TestCase):
    def setUp(self):
        try:
            import resize_png_to_screen
        except ImportError:  # tkinter missing
            self.skipTest("tkinter not available")
        self.mod = resize_png_to_screen

    def test_parse_size(self):
        self.assertEqual(self.mod.parse_size("160X120"), (160, 120))
        for bad in ("160", "axb", "0x10", "-1x10"):
            with self.assertRaises(argparse.ArgumentTypeError):
                self.mod.parse_size(bad)

    def test_centered_box_keeps_ratio_and_centre(self):
        for got, want in zip(self.mod.centered_box(400, 100, 4 / 3), (200 - 200 / 3, 0, 200 + 200 / 3, 100)):
            self.assertAlmostEqual(got, want)
        x0, y0, x1, y1 = self.mod.centered_box(100, 400, 4 / 3)
        self.assertEqual((x0, x1), (0, 100))
        self.assertAlmostEqual((y0 + y1) / 2, 200)

    def test_moved_box_is_clamped(self):
        self.assertEqual(self.mod.moved_box((10, 10, 50, 40), 999, -999, 100, 100), (60, 0, 100, 30))

    def test_crop_and_scale_size_and_nearest(self):
        img = Image.new("RGBA", (4, 2))
        img.putdata([(255, 0, 0, 255)] * 2 + [(0, 0, 255, 255)] * 2 + [(0, 0, 255, 255)] * 4)
        out = self.mod.crop_and_scale(img, (0, 0, 4, 2), (8, 4), nearest=True)
        self.assertEqual(out.size, (8, 4))
        self.assertEqual(out.getpixel((0, 0)), (255, 0, 0, 255))

    def test_main_auto_writes_default_named_png(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp, "pic.png")
            Image.new("RGB", (400, 200), (10, 20, 30)).save(src)
            with mock.patch.object(sys, "argv", ["x", str(src), "--auto"]):
                self.mod.main()
            self.assertEqual(Image.open(Path(tmp, "pic_160x120.png")).size, (160, 120))


if __name__ == "__main__":
    unittest.main()


class FontToCTest(unittest.TestCase):
    def test_pack_is_msb_first_without_row_padding(self):
        self.assertEqual(pack([[1, 0, 1], [1, 1, 0], [0, 0, 1]]), [0b10111000, 0b10000000])
        self.assertEqual(pack([]), [])

    def test_glyph_boxes_and_advances(self):
        from PIL import ImageFont
        font = ImageFont.load_default(20)
        rows, _, y_off, advance = render_glyph(font, "H", 128)
        self.assertTrue(rows and any(any(r) for r in rows) and y_off < 0 and advance > 0)
        self.assertEqual(render_glyph(font, " ", 128)[0], [])
        self.assertLess(render_glyph(font, "i", 128)[3], render_glyph(font, "W", 128)[3])

    def test_output_has_one_glyph_per_character(self):
        from PIL import ImageFont
        with mock.patch("font_to_c.ImageFont.truetype", return_value=ImageFont.load_default(14)):
            text, size = font_convert("f.ttf", 14, "T14", 128, "")
        self.assertEqual(text.count("    { "), 95)
        self.assertIn("const GFXfont T14", text)
        self.assertGreater(size, 0)


class PackageLauncherTest(unittest.TestCase):
    def make_src(self, d, with_launcher=True):
        src = Path(d) / "launcher"
        (src / "themes").mkdir(parents=True)
        (src / "assets").mkdir()
        (src / "icons").mkdir()
        if with_launcher:
            (src / "launcher.lua").write_text("print('hi')\n")
        (src / "themes" / "t.lua").write_text("return {}\n")
        (src / "assets" / "power.bin").write_bytes(b"PPF1" + bytes(20))
        (src / "icons" / "power.png").write_bytes(b"art, never shipped")
        return src

    def test_sum_matches_files_and_backup_is_identical(self):
        import zlib
        with tempfile.TemporaryDirectory() as d:
            out = Path(d) / "card"
            folders = package(self.make_src(d), out)
            self.assertEqual([f.name for f in folders], ["launcher", "launcher.bak"])
            main, backup = folders
            lines = [l for l in (main / "launcher.sum").read_text().splitlines() if not l.startswith("#")]
            self.assertEqual([l.split()[2] for l in lines], ["assets/power.bin", "launcher.lua", "themes/t.lua"])
            for line in lines:
                crc, size, rel = line.split()
                data = (main / rel).read_bytes()
                self.assertEqual((int(crc, 16), int(size)), (zlib.crc32(data), len(data)))
            self.assertFalse((main / "icons").exists())              # art stays off the card
            for rel in ("launcher.sum", "launcher.lua", "themes/t.lua", "assets/power.bin"):
                self.assertEqual((main / rel).read_bytes(), (backup / rel).read_bytes())

    def test_rebuild_removes_stale_files_and_no_backup_option(self):
        with tempfile.TemporaryDirectory() as d:
            src, out = self.make_src(d), Path(d) / "card"
            (out / "system" / "launcher").mkdir(parents=True)
            (out / "system" / "launcher" / "old.lua").write_text("stale")
            folders = package(src, out, backup=False)
            self.assertEqual(len(folders), 1)
            self.assertFalse((folders[0] / "old.lua").exists())

    def test_missing_launcher_lua_is_an_error(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(SystemExit):
                package(self.make_src(d, with_launcher=False), Path(d) / "card")
