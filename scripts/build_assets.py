#!/usr/bin/env python3
"""Build the assets for every app and for the built-in menu, ready for the simulator or the SD card.

Usage: build_assets.py [--app NAME] [--sd SD_DIR] [--little-endian]

For each apps/<name>/art folder, converts the PNGs to apps/<name>/assets (see
convert_png_to_bin.py). The simulator reads apps/<name>/assets directly.

The built-in menu is built the same way, from its icons folder to its assets folder
(PicoFirmware/src/launcher/icons -> PicoFirmware/src/launcher/assets). Build only it with
--app launcher. The built-ins go into the firmware image, not onto the card, so --sd skips them.

With --sd, the built assets are also copied to SD_DIR/<name>/, so SD_DIR is the folder
on the card that holds the games, e.g. --sd /Volumes/SDCARD/games.

Requires Pillow: pip install --group tools
"""
import argparse
import shutil
import sys
from pathlib import Path

from convert_png_to_bin import SOURCE_FOLDERS, convert_folder, default_out_dir

ROOT = Path(__file__).resolve().parent.parent
APPS_DIR = ROOT / "apps"
# Built-in Lua folders that have art of their own. Add quickmenu, settings and so on here
BUILTIN_DIRS = {"launcher": ROOT / "PicoFirmware" / "src" / "launcher"}


def art_folder(app_dir: Path) -> Path | None:
    """The folder of PNGs in an app or built-in folder, or None if it has none"""
    return next((app_dir / n for n in SOURCE_FOLDERS if (app_dir / n).is_dir()), None)


def build_app(app_dir: Path, big_endian: bool, sd_dir: Path | None) -> None:
    """Converts the app's art to assets, and copies the assets to the SD card if given"""
    art_dir = art_folder(app_dir)
    assets_dir = default_out_dir(art_dir)

    print(f"[{app_dir.name}]")
    convert_folder(art_dir, assets_dir, big_endian)

    if sd_dir is not None:
        dest = sd_dir / app_dir.name
        shutil.rmtree(dest, ignore_errors=True)  # so renamed or removed images don't linger on the card
        shutil.copytree(assets_dir, dest)
        print(f"copied {assets_dir} -> {dest}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--app", help="only build this app (a folder name under apps/, or 'launcher')")
    parser.add_argument("--sd", type=Path, help="also copy the built assets to SD_DIR/<app>/")
    parser.add_argument("--little-endian", action="store_true",
                        help="store pixels little-endian (default: big-endian)")
    args = parser.parse_args()

    if args.sd is not None and not args.sd.is_dir():
        sys.exit(f"error: {args.sd} is not a folder (SD Card may not be mounted)")

    builtin = BUILTIN_DIRS.get(args.app)
    if builtin:
        jobs = [(builtin, None)]
    else:
        app_dirs = [APPS_DIR / args.app] if args.app else sorted(APPS_DIR.iterdir())
        jobs = [(d, args.sd) for d in app_dirs]
        if not args.app:
            jobs += [(d, None) for d in BUILTIN_DIRS.values()]  # built into the firmware: never copied to the card
    jobs = [(d, sd) for d, sd in jobs if art_folder(d)]
    if not jobs:
        sys.exit(f"error: no apps with an art/ folder in {APPS_DIR}")

    for app_dir, sd in jobs:
        build_app(app_dir, not args.little_endian, sd)


if __name__ == "__main__":
    main()
