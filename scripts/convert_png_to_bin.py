#!/usr/bin/env python3
"""Convert every PNG in a folder to the PPF1 .bin format.

Usage: convert_png_to_bin.py <png_folder> [-o OUT_DIR] [--little-endian]

Output goes to OUT_DIR. By default a folder named 'art' or 'icons' writes to the 'assets'
folder next to it (apps/konpira/art -> apps/konpira/assets); any other folder writes in place.

Requires Pillow: pip install pillow

File layout (header fields little-endian):
    0   4  magic "PPF1"
    4   2  width
    6   2  height
    8   1  format (0 = RGB565, 1 = RGB565 with colour key)
    9   1  frames (always 1 here)
    10  2  colour key (RGB565, ignored for format 0)
    12  .. pixels, row-major from the top-left, 2 bytes each
"""
import argparse
import struct
import sys
from pathlib import Path

from PIL import Image

SOURCE_FOLDERS = ("art", "icons")  # PNG folders whose output goes to a sibling 'assets' folder
MAGIC = b"PPF1"
FORMAT_RGB565 = 0
FORMAT_RGB565_KEYED = 1
COLOUR_KEY = 0xF81F  # magenta
ALPHA_THRESHOLD = 128


def rgb565(r: int, g: int, b: int) -> int:
    """Converts rgb value to 16b int"""
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def convert(png_path: Path, out_path: Path, big_endian: bool) -> tuple[int, int, int]:
    """Given a png path, uses rgb565(...) to create a binary file of the rgb values"""
    img = Image.open(png_path).convert("RGBA")
    width, height = img.size
    pixel_order = ">H" if big_endian else "<H"

    pixels = bytearray()
    keyed = False
    raw = img.tobytes()
    for r, g, b, a in zip(raw[0::4], raw[1::4], raw[2::4], raw[3::4]):
        if a < ALPHA_THRESHOLD:
            value = COLOUR_KEY
            keyed = True
        else:
            value = rgb565(r, g, b)
            if value == COLOUR_KEY:
                value ^= 1  # nudge so opaque pixels never match the key
        pixels += struct.pack(pixel_order, value)

    fmt = FORMAT_RGB565_KEYED if keyed else FORMAT_RGB565
    header = MAGIC + struct.pack("<HHBBH", width, height, fmt, 1, COLOUR_KEY)
    out_path.write_bytes(header + pixels)
    return width, height, fmt


def default_out_dir(folder: Path) -> Path:
    """An 'art' or 'icons' folder writes to the 'assets' folder next to it; any other folder writes in place"""
    if folder.resolve().name in SOURCE_FOLDERS:
        return folder.resolve().parent / "assets"
    return folder


def convert_folder(folder: Path, out_dir: Path, big_endian: bool) -> int:
    """Converts every png in folder to a .bin in out_dir, returns how many were converted"""
    pngs = sorted(folder.glob("*.png"))
    if not pngs:
        print(f"warning: no .png files in {folder}, skipped")
        return 0

    out_dir.mkdir(parents=True, exist_ok=True)

    for png in pngs:
        out_path = out_dir / (png.stem + ".bin")
        width, height, fmt = convert(png, out_path, big_endian)
        print(f"{png.name} -> {out_path} ({width}x{height}, format {fmt})")
    return len(pngs)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("folder", type=Path, help="folder containing .png files")
    parser.add_argument("-o", "--out", type=Path,
                        help="output folder (default: ../assets if the input folder is named 'art' or 'icons', else the input folder)")
    parser.add_argument("--little-endian", action="store_true",
                        help="store pixels little-endian (default: big-endian, as most SPI displays expect)")
    args = parser.parse_args()

    if not args.folder.is_dir():
        sys.exit(f"error: {args.folder} is not a folder")

    if not convert_folder(args.folder, args.out or default_out_dir(args.folder), not args.little_endian):
        sys.exit(1)


if __name__ == "__main__":
    main()
