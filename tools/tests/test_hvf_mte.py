import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
EMULATOR = ROOT / "build-macos/dm2q-emu"
OBJCOPY = shutil.which("llvm-objcopy") or "/opt/homebrew/opt/llvm/bin/llvm-objcopy"


@unittest.skipUnless(platform.system() == "Darwin" and platform.machine() == "arm64"
                     and EMULATOR.exists() and Path(OBJCOPY).exists(),
                     "requires a built Apple silicon emulator and llvm-objcopy")
class HvfMteTests(unittest.TestCase):
    def run_guest(self, branch_prologue):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            obj, image = directory / "guest.o", directory / "Image"
            command = ["xcrun", "clang", "--target=aarch64-none-elf", "-c",
                       str(ROOT / "tools/tests/hvf-mte.S"), "-o", str(obj)]
            if branch_prologue:
                command.append("-DBRANCH_PROLOGUE=1")
            subprocess.run(command, check=True, capture_output=True)
            subprocess.run([OBJCOPY, "-O", "binary", str(obj), str(image)], check=True, capture_output=True)
            result = subprocess.run(
                [str(EMULATOR), "--backend", "hvf", "--display", "headless", "--cores", "1",
                 "--ram", "64M", "--kernel", str(image), "--run-seconds", "5", "--log", "warn"],
                env={**os.environ, "DM2Q_GPU_BACKEND": "software"},
                capture_output=True, text=True, timeout=15, cwd=ROOT)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("HVF_MTE_OK", result.stdout, result.stdout + result.stderr)
            self.assertNotIn("HVF_MTE_FAIL", result.stdout)

    def test_mte_and_real_exception_with_stack_prologue(self):
        self.run_guest(False)

    def test_mte_and_real_exception_with_branch_prologue(self):
        self.run_guest(True)


if __name__ == "__main__":
    unittest.main()
