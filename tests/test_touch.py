"""Builds touch.c for the laptop and replays tests/touch_vectors/ through it (needs a C compiler)."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FIRMWARE = ROOT / "PicoFirmware"
# Raw = pixel, so the vectors can be written in screen coordinates
CALIBRATION = ["-DTOUCH_SWAP_XY=0", "-DTOUCH_INVERT_X=0", "-DTOUCH_INVERT_Y=0",
               "-DTOUCH_X_RAW_MIN=0", "-DTOUCH_X_RAW_MAX=319", "-DTOUCH_Y_RAW_MIN=0", "-DTOUCH_Y_RAW_MAX=239"]


@unittest.skipUnless(shutil.which("cc"), "no C compiler")
class TouchVectorTest(unittest.TestCase):
    def test_vectors(self):
        vectors = sorted((ROOT / "tests" / "touch_vectors").glob("*.csv"))
        self.assertTrue(vectors)
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp, "test_touch")
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", *CALIBRATION,
                            "-I", FIRMWARE / "include", FIRMWARE / "src/input/touch.c",
                            FIRMWARE / "tests/test_touch.c", "-o", exe], check=True)
            result = subprocess.run([exe, *vectors], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout)


if __name__ == "__main__":
    unittest.main()
