import contextlib
import importlib.util
import io
import os
from pathlib import Path
import platform
import re
import shutil
import struct
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
EMULATOR = ROOT / "build-macos/dm2q-emu"
OBJCOPY = shutil.which("llvm-objcopy") or "/opt/homebrew/opt/llvm/bin/llvm-objcopy"
SPEC = importlib.util.spec_from_file_location("firmware", ROOT / "tools/build-firmware.py")
firmware = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(firmware)


@unittest.skipUnless(platform.system() == "Darwin" and platform.machine() == "arm64"
                     and EMULATOR.exists() and Path(OBJCOPY).exists(), "requires the Apple silicon build and LLVM")
class RecoveryBootconfigTests(unittest.TestCase):
    def run_recovery(self, own_bootconfig):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            images = []
            for stage in ("normal", "recovery"):
                obj, image = directory / (stage + ".o"), directory / (stage + ".Image")
                command = ["xcrun", "clang", "--target=aarch64-none-elf", "-c",
                           str(ROOT / "tools/tests/recovery-bootconfig.S"), "-o", str(obj)]
                if stage == "recovery": command.append("-DRECOVERY_STAGE=1")
                subprocess.run(command, check=True, capture_output=True)
                subprocess.run([OBJCOPY, "-O", "binary", str(obj), str(image)], check=True, capture_output=True)
                images.append(image)
            vendor_config = firmware.bootconfig_block(b"androidboot.hardware=qcom\n")
            recovery_config = firmware.bootconfig_block(b"androidboot.hardware=recovery_board\n")
            recovery_ramdisk = b"RECOVERY_PAYLOAD" + (recovery_config if own_bootconfig else b"")
            normal_ramdisk = directory / "normal-initrd"
            normal_ramdisk.write_bytes(b"NORMAL_PAYLOAD" + vendor_config)

            kernel = images[1].read_bytes()
            header = bytearray(4096)
            header[:8] = b"ANDROID!"
            struct.pack_into("<I", header, 8, len(kernel))
            struct.pack_into("<I", header, 16, len(recovery_ramdisk))
            struct.pack_into("<II", header, 36, 4096, 2)
            recovery = directory / "recovery.img"
            recovery.write_bytes(header + kernel + bytes(-len(kernel) % 4096) + recovery_ramdisk)
            layout = [{"name": "recovery", "start": 1 << 20, "size": 1 << 20, "source": recovery.name}]
            disk = directory / "disk.img"
            with contextlib.redirect_stdout(io.StringIO()):
                firmware.build_disk(str(disk), layout, 1024, str(directory))
            dump = directory / "ram.bin"
            result = subprocess.run(
                [str(EMULATOR), "--backend", "hvf", "--display", "headless", "--cores", "1", "--ram", "64M",
                 "--kernel", str(images[0]), "--initrd", str(normal_ramdisk), "--disk", str(disk), "--disk-read-only",
                 "--run-seconds", "5", "--ram-dump", str(dump)], cwd=ROOT,
                env={**os.environ, "DM2Q_GPU_BACKEND": "software"}, capture_output=True, text=True, timeout=15)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("RECOVERY_BOOT_OK", result.stdout, result.stdout + result.stderr)
            placements = re.findall(r"machine: initrd .* loaded at 0x([0-9a-f]+) \((\d+) bytes", result.stdout + result.stderr)
            self.assertGreaterEqual(len(placements), 2, result.stdout + result.stderr)
            address, length = int(placements[-1][0], 16), int(placements[-1][1])
            expected = recovery_ramdisk if own_bootconfig else recovery_ramdisk + vendor_config
            self.assertEqual(length, len(expected))
            with dump.open("rb") as memory:
                memory.seek(address - 0x64000000)
                self.assertEqual(memory.read(length), expected)

    def test_recovery_inherits_vendor_bootconfig(self):
        self.run_recovery(False)

    def test_recovery_preserves_its_existing_bootconfig(self):
        self.run_recovery(True)


if __name__ == "__main__":
    unittest.main()
