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
                     "requires the Apple silicon build and LLVM")
class UsbVbusTests(unittest.TestCase):
    def test_vbus_withdrawal_blocks_reconnection_until_restored(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            obj, image = directory / "guest.o", directory / "Image"
            subprocess.run(["xcrun", "clang", "--target=aarch64-none-elf", "-c",
                            str(ROOT / "tools/tests/usb-vbus.S"), "-o", str(obj)],
                           check=True, capture_output=True)
            subprocess.run([OBJCOPY, "-O", "binary", str(obj), str(image)],
                           check=True, capture_output=True)
            result = subprocess.run(
                [str(EMULATOR), "--backend", "hvf", "--display", "headless", "--cores", "1",
                 "--ram", "64M", "--kernel", str(image), "--run-seconds", "5", "--log", "warn"],
                env={**os.environ, "DM2Q_GPU_BACKEND": "software", "DM2Q_USB_CABLE_ATTACHED": "1",
                     "DM2Q_USB_ADB_PORT": "0"},
                capture_output=True, text=True, timeout=15, cwd=ROOT)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("USB_VBUS_OK", result.stdout, result.stdout + result.stderr)
            self.assertNotIn("USB_VBUS_FAIL", result.stdout)
