"""Builds input.c for the laptop and replays tests/input_vectors/ through it (needs a C compiler)."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FIRMWARE = ROOT / "PicoFirmware"


@unittest.skipUnless(shutil.which("cc"), "no C compiler")
class InputVectorTest(unittest.TestCase):
    def test_vectors(self):
        vectors = sorted((ROOT / "tests" / "input_vectors").glob("*.csv"))
        self.assertTrue(vectors)
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp, "test_input")
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", FIRMWARE / "include",
                            FIRMWARE / "src/input/input.c", FIRMWARE / "tests/test_input.c",
                            "-lm", "-o", exe], check=True)
            result = subprocess.run([exe, *vectors], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout)


if __name__ == "__main__":
    unittest.main()
