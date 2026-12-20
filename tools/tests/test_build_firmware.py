import contextlib
import importlib.util
import io
import json
from pathlib import Path
import struct
import tarfile
import tempfile
import unittest
from unittest import mock
import zipfile


SCRIPT = Path(__file__).resolve().parents[1] / "build-firmware.py"
SPEC = importlib.util.spec_from_file_location("build_firmware", SCRIPT)
firmware = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(firmware)


def vendor_image(identities):
    dtbs = bytearray()
    for model, msm_id in identities:
        root = firmware.Node("")
        root.properties["model"] = model.encode() + b"\0"
        root.properties["qcom,msm-id"] = struct.pack(">2I", *msm_id)
        root.properties["compatible"] = b"qcom,test\0"
        dtbs.extend(firmware.serialise_fdt(root, [], 0))
        dtbs.extend(b"\0" * (-len(dtbs) % 4))
    header = bytearray(4096)
    struct.pack_into("<8sII", header, 0, b"VNDRBOOT", 4, 4096)
    struct.pack_into("<II", header, 2096, 2128, len(dtbs))
    return bytes(header + dtbs)


def package(path, image, archive_names=("AP_TEST.tar.md5",), member_name="vendor_boot.img"):
    payload = io.BytesIO()
    with tarfile.open(fileobj=payload, mode="w") as archive:
        entry = tarfile.TarInfo(member_name)
        entry.size = len(image)
        archive.addfile(entry, io.BytesIO(image))
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as outer:
        for name in archive_names:
            outer.writestr(name, payload.getvalue())


class FirmwareInspectionTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.zip = self.root / "firmware.zip"

    def call_main(self, *arguments):
        output = io.StringIO()
        with mock.patch("sys.argv", [str(SCRIPT), str(self.zip), *map(str, arguments)]), \
                mock.patch.object(firmware.shutil, "which", return_value="lz4"), \
                contextlib.redirect_stdout(output), contextlib.redirect_stderr(io.StringIO()):
            firmware.main()
        return output.getvalue()

    def test_supported_soc_can_be_after_another_tree(self):
        package(self.zip, vendor_image([("Cape", (0x212, 0x10000)), ("Kalama v2", (0x207, 0x20000))]))
        report = firmware.inspect_firmware(self.zip)
        self.assertTrue(report["soc_compatible"])
        self.assertEqual([tree["model"] for tree in report["device_trees"]], ["Cape", "Kalama v2"])

    def test_f7210_soc_is_rejected_before_creating_output_or_work(self):
        package(self.zip, vendor_image([("Cape", (0x212, 0x10000)), ("Waipio v2", (0x1C9, 0x20000))]))
        output, work = self.root / "output", self.root / "work"
        with self.assertRaises(SystemExit) as caught:
            self.call_main(output, "--work", work)
        self.assertEqual(caught.exception.code, 1)
        self.assertFalse(output.exists())
        self.assertFalse(work.exists())

    def test_wrong_kalama_revision_is_incompatible(self):
        package(self.zip, vendor_image([("Kalama v1", (0x207, 0x10000))]))
        self.assertFalse(firmware.inspect_firmware(self.zip)["soc_compatible"])

    def test_inspect_reports_unsupported_soc_without_writing_files(self):
        package(self.zip, vendor_image([("Cape", (0x212, 0x10000))]))
        before = set(self.root.iterdir())
        report = json.loads(self.call_main("--inspect"))
        self.assertFalse(report["soc_compatible"])
        self.assertEqual(set(self.root.iterdir()), before)

    def test_build_requires_output(self):
        with self.assertRaises(SystemExit) as caught:
            self.call_main()
        self.assertEqual(caught.exception.code, 2)

    def test_missing_ap_archive(self):
        package(self.zip, b"", archive_names=("BL_TEST.tar.md5",))
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            firmware.inspect_firmware(self.zip)

    def test_ambiguous_ap_archives(self):
        package(self.zip, b"", archive_names=("AP_ONE.tar.md5", "AP_TWO.tar.md5"))
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            firmware.inspect_firmware(self.zip)

    def test_missing_vendor_boot(self):
        package(self.zip, b"", member_name="boot.img")
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            firmware.inspect_firmware(self.zip)

    def test_invalid_vendor_boot(self):
        package(self.zip, b"invalid image")
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            firmware.inspect_firmware(self.zip)

    def test_factory_partition_follows_efs_mount_not_vendor_efs_mount(self):
        contents = (b"/dev/block/by-name/efs /mnt/vendor/efs ext4 defaults wait\n"
                    b"/dev/block/by-name/sec_efs /efs ext4 defaults wait\n")
        payload = io.BytesIO()
        with tarfile.open(fileobj=payload, mode="w") as archive:
            entry = tarfile.TarInfo("first_stage_ramdisk/fstab.qcom")
            entry.size = len(contents)
            archive.addfile(entry, io.BytesIO(contents))
        self.assertEqual(firmware.efs_partition_from_ramdisk(payload.getvalue()), "sec_efs")

    def test_legacy_factory_partition_is_preserved(self):
        contents = b"/dev/block/by-name/efs /efs ext4 defaults wait\n"
        payload = io.BytesIO()
        with tarfile.open(fileobj=payload, mode="w") as archive:
            entry = tarfile.TarInfo("fstab.qcom")
            entry.size = len(contents)
            archive.addfile(entry, io.BytesIO(contents))
        self.assertEqual(firmware.efs_partition_from_ramdisk(payload.getvalue()), "efs")


if __name__ == "__main__":
    unittest.main()
