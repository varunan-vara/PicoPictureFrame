#!/usr/bin/env python3
"""Build the launcher folder for the SD card, with the checksum list the firmware checks at boot.

Usage: package_launcher.py [--out DIR] [--src DIR] [--no-backup]

Copies the launcher (default PicoFirmware/src/launcher: launcher.lua, themes/*.lua and the built
assets/*.bin) to DIR/system/launcher/ and writes launcher.sum next to it, one line per file:
`<crc32 as 8 hex digits> <size in bytes> <path>`. Unless --no-backup, the same folder is also
written to DIR/system/launcher.bak/, which the firmware falls back to if the main one fails.
DIR defaults to ./sdcard: copy its contents to the root of a FAT32 card.

Build the icons first: scripts/build_assets.py --app launcher. See doc/spec/boot.md.
"""
import argparse
import shutil
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_SRC = ROOT / "PicoFirmware" / "src" / "launcher"
# What goes on the card. art sources (icons/*.png) and anything else stay off it
SHIPPED = ("*.lua", "themes/*.lua", "assets/*.bin")


def files_to_ship(src: Path) -> list[Path]:
    """Relative paths of the files to copy, sorted so the sum file is the same every run"""
    found = sorted({p.relative_to(src) for pattern in SHIPPED for p in src.glob(pattern) if p.is_file()})
    if Path("launcher.lua") not in found:
        sys.exit(f"error: {src / 'launcher.lua'} not found")
    return found


def sum_line(src: Path, rel: Path) -> str:
    data = (src / rel).read_bytes()
    return f"{zlib.crc32(data):08x} {len(data)} {rel.as_posix()}"


def write_folder(src: Path, files: list[Path], dest: Path, sum_text: str) -> None:
    if dest.exists():
        shutil.rmtree(dest)          # a stale file from an older build must not survive and confuse a debug session
    for rel in files:
        (dest / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src / rel, dest / rel)
    (dest / "launcher.sum").write_text(sum_text, newline="\n")


def package(src: Path, out: Path, backup: bool = True) -> list[Path]:
    """Returns the folders written"""
    files = files_to_ship(src)
    if not any(f.parts[0] == "assets" for f in files):
        print("warning: no assets/*.bin: run scripts/build_assets.py --app launcher first", file=sys.stderr)
    sum_text = "# launcher.sum: crc32 size path. Written by scripts/package_launcher.py\n" + \
               "".join(sum_line(src, f) + "\n" for f in files)
    folders = [out / "system" / "launcher"] + ([out / "system" / "launcher.bak"] if backup else [])
    for folder in folders:
        write_folder(src, files, folder, sum_text)
    return folders


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--src", type=Path, default=DEFAULT_SRC)
    parser.add_argument("--out", type=Path, default=Path("sdcard"))
    parser.add_argument("--no-backup", action="store_true")
    args = parser.parse_args()
    for folder in package(args.src, args.out, not args.no_backup):
        print(f"wrote {folder} ({len(list(folder.rglob('*')))} entries)")


if __name__ == "__main__":
    main()
