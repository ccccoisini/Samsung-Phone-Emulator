import argparse
import gzip
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tarfile
import uuid
import zipfile
import zlib

BLOCK = 4096
ALIGN_BLOCKS = 256
ENTRY_COUNT = 128
ENTRY_BYTES = 128
ENTRY_BLOCKS = ENTRY_COUNT * ENTRY_BYTES // BLOCK
COPY_CHUNK = 8 * 1024 * 1024
USERDATA_BYTES = 16 * 1024 * 1024 * 1024
LINUX_DATA_GUID = uuid.UUID("0fc63daf-8483-4772-8e79-3d69d8477de4")
DISK_GUID = uuid.UUID("9b20ea7f-f001-41ce-ba4f-321a36847731")
PARTITION_NAMESPACE = uuid.UUID("5d1c6c2e-4f7e-4b1a-9a53-6d3251a1e6a0")

ARCHIVES = ("BL_", "AP_", "CP_", "CSC_")
PIT_SKIP = {"pgpt0", "pgpt1", "pgpt2", "pgpt3", "pgpt4", "pgpt5",
            "sgpt0", "sgpt1", "sgpt2", "sgpt3", "sgpt4", "sgpt5",
            "pit", "md5", "pad"}

SPARSE_MAGIC = 0xED26FF3A
SPARSE_RAW = 0xCAC1
SPARSE_FILL = 0xCAC2
SPARSE_SKIP = 0xCAC3
SPARSE_CRC = 0xCAC4

FDT_MAGIC = 0xD00DFEED
FDT_BEGIN_NODE = 1
FDT_END_NODE = 2
FDT_PROP = 3
FDT_NOP = 4
FDT_END = 9
DTBO_MAGIC = 0xD7B7AB1E

KALAMA_V2_MSM_ID = (0x207, 0x20000)
RAMDISK_TYPE_RECOVERY = 2
BOOTCONFIG_MAGIC = b"#BOOTCONFIG\n"

EMULATOR_BOOT_ARGS = ("console=ttyMSM0,115200 earlycon=qcom_geni,mmio32,0xa9c000 nokaslr kvm-arm.mode=none "
                      "androidboot.boot_devices=soc/1d84000.ufshc androidboot.bootdevice=1d84000.ufshc "
                      "androidboot.force_normal_boot=1 androidboot.serialno=DM2QEMU0001 "
                      "msm_drm.dsi_display0=ss_dsi_panel_S6E3FAC_AMB655AY01_FHD:config0")


def fail(message):
    print("build-firmware: " + message, file=sys.stderr)
    sys.exit(1)


def step(message):
    print("==> " + message, flush=True)


def sha256_file(path):
    digest = hashlib.sha256()

    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(COPY_CHUNK), b""):
            digest.update(chunk)

    return digest.hexdigest()


def unpack_zip(zip_path, tar_dir):
    os.makedirs(tar_dir, exist_ok=True)
    done = os.path.join(tar_dir, ".done")

    if os.path.exists(done):
        step("archives already unpacked")
        return

    step("unpacking " + os.path.basename(zip_path))
    subprocess.run(["unzip", "-o", "-q", zip_path, "-d", tar_dir], check=True)
    open(done, "w").close()


def find_archive(tar_dir, prefix):
    names = sorted(name for name in os.listdir(tar_dir) if name.startswith(prefix) and name.endswith(".tar.md5"))
    if len(names) != 1: fail("expected one %s*.tar.md5 in %s, found %d" % (prefix, tar_dir, len(names)))

    return os.path.join(tar_dir, names[0])


def verify_md5(archive):
    size = os.path.getsize(archive)

    with open(archive, "rb") as handle:
        handle.seek(max(0, size - 1024))
        tail = handle.read()

    trailer = tail[tail.rfind(b"\0") + 1:]
    fields = trailer.split()
    if len(fields) != 2 or len(fields[0]) != 32: fail("no md5 trailer in " + archive)

    expected = fields[0].decode()
    digest = hashlib.md5()
    remaining = size - len(trailer)

    with open(archive, "rb") as handle:
        while remaining > 0:
            chunk = handle.read(min(COPY_CHUNK, remaining))
            if not chunk: fail("short read in " + archive)

            digest.update(chunk)
            remaining -= len(chunk)

    if digest.hexdigest() != expected: fail("md5 mismatch in " + os.path.basename(archive))


def list_members(archive):
    result = subprocess.run(["tar", "-tf", archive], check=True, capture_output=True, text=True)

    return [line for line in result.stdout.splitlines() if line and not line.endswith("/") and not line.startswith("meta-data")]


def extract_member(archive, member, image_dir):
    output_name = member[:-4] if member.endswith(".lz4") else member
    output = os.path.join(image_dir, output_name)
    marker = output + ".done"

    if os.path.exists(marker): return output_name

    step("extracting " + member)
    temporary = output + ".partial"

    with open(temporary, "wb") as handle:
        tar = subprocess.Popen(["tar", "-xOf", archive, member], stdout=subprocess.PIPE)

        if member.endswith(".lz4"):
            subprocess.run(["lz4", "-d", "-c", "-"], stdin=tar.stdout, stdout=handle, check=True)
        else:
            shutil.copyfileobj(tar.stdout, handle, COPY_CHUNK)

        tar.stdout.close()
        if tar.wait() != 0: fail("tar failed on " + member)

    os.replace(temporary, output)
    open(marker, "w").close()

    return output_name


def extract_all(tar_dir, image_dir):
    os.makedirs(image_dir, exist_ok=True)
    records = []

    for prefix in ARCHIVES:
        archive = find_archive(tar_dir, prefix)
        verified = archive + ".verified"

        if not os.path.exists(verified):
            step("checking md5 of " + os.path.basename(archive))
            verify_md5(archive)
            open(verified, "w").close()

        for member in list_members(archive):
            output_name = extract_member(archive, member, image_dir)
            records.append({"archive": os.path.basename(archive), "member": member, "file": output_name,
                            "size": os.path.getsize(os.path.join(image_dir, output_name))})

    return records


def read_pit(image_dir):
    names = [name for name in os.listdir(image_dir) if name.endswith(".pit")]
    if len(names) != 1: fail("expected one .pit file, found %d" % len(names))

    with open(os.path.join(image_dir, names[0]), "rb") as handle:
        data = handle.read()

    magic, count = struct.unpack_from("<II", data, 0)
    if magic != 0x12349876: fail("bad pit magic")

    entries = []

    for index in range(count):
        base = 28 + index * 132
        block_start, block_count = struct.unpack_from("<II", data, base + 20)
        name = data[base + 36:base + 68].split(b"\0")[0].decode().lower()
        file_name = data[base + 68:base + 100].split(b"\0")[0].decode()
        entries.append({"name": name, "blocks": block_count, "file": file_name})

    return names[0], entries


def is_sparse(path):
    with open(path, "rb") as handle:
        header = handle.read(4)

    return len(header) == 4 and struct.unpack("<I", header)[0] == SPARSE_MAGIC


def expanded_size(path):
    if not is_sparse(path): return os.path.getsize(path)

    with open(path, "rb") as handle:
        header = handle.read(28)

    block_bytes, total_blocks = struct.unpack_from("<II", header, 12)

    return block_bytes * total_blocks


def plan_layout(pit_entries, image_dir):
    available = set(os.listdir(image_dir))
    layout = []
    cursor = ALIGN_BLOCKS

    for entry in pit_entries:
        name = entry["name"]
        if name in PIT_SKIP: continue
        if entry["blocks"] == 0 and name != "userdata": continue

        source = entry["file"] if entry["file"] in available else None
        size = entry["blocks"] * BLOCK

        if name == "userdata":
            size = USERDATA_BYTES
            if source: size = max(size, align_up(expanded_size(os.path.join(image_dir, source)), BLOCK))

        if source and expanded_size(os.path.join(image_dir, source)) > size:
            fail("%s is larger than its partition %s" % (source, name))

        layout.append({"name": name, "start": cursor * BLOCK, "size": size, "source": source})
        cursor = align_up(cursor + size // BLOCK, ALIGN_BLOCKS)

    total_blocks = cursor + ALIGN_BLOCKS

    return layout, total_blocks


def align_up(value, alignment):
    return (value + alignment - 1) // alignment * alignment


def write_payload(disk, offset, path):
    if is_sparse(path):
        write_sparse(disk, offset, path)
        return

    with open(path, "rb") as source:
        position = offset

        for chunk in iter(lambda: source.read(COPY_CHUNK), b""):
            if chunk.count(0) != len(chunk):
                disk.seek(position)
                disk.write(chunk)

            position += len(chunk)


def write_sparse(disk, offset, path):
    with open(path, "rb") as source:
        header = source.read(28)
        _, major, _, header_bytes, chunk_header_bytes, block_bytes, _, chunk_count, _ = struct.unpack("<IHHHHIIII", header)
        if major != 1: fail("unsupported sparse version in " + path)

        source.seek(header_bytes)
        position = offset

        for _ in range(chunk_count):
            chunk_header = source.read(chunk_header_bytes)
            chunk_type, _, chunk_blocks, total_bytes = struct.unpack_from("<HHII", chunk_header)
            data_bytes = total_bytes - chunk_header_bytes
            length = chunk_blocks * block_bytes

            if chunk_type == SPARSE_RAW:
                remaining = length

                while remaining > 0:
                    chunk = source.read(min(COPY_CHUNK, remaining))
                    if chunk.count(0) != len(chunk):
                        disk.seek(position + length - remaining)
                        disk.write(chunk)

                    remaining -= len(chunk)
            elif chunk_type == SPARSE_FILL:
                pattern = source.read(4)

                if pattern != b"\0\0\0\0":
                    disk.seek(position)
                    filled = pattern * (COPY_CHUNK // 4)
                    remaining = length

                    while remaining > 0:
                        disk.write(filled[:min(len(filled), remaining)])
                        remaining -= min(len(filled), remaining)
            elif chunk_type == SPARSE_SKIP or chunk_type == SPARSE_CRC:
                source.seek(data_bytes, os.SEEK_CUR)
            else:
                fail("unknown sparse chunk 0x%x in %s" % (chunk_type, path))

            position += length


def gpt_entries(layout):
    table = bytearray(ENTRY_COUNT * ENTRY_BYTES)

    for index, partition in enumerate(layout):
        first = partition["start"] // BLOCK
        last = first + partition["size"] // BLOCK - 1
        unique = uuid.uuid5(PARTITION_NAMESPACE, partition["name"])
        name = partition["name"].encode("utf-16-le")[:72]
        struct.pack_into("<16s16sQQQ72s", table, index * ENTRY_BYTES, LINUX_DATA_GUID.bytes_le, unique.bytes_le,
                         first, last, 0, name)

    return bytes(table)


def gpt_header(current, backup, entries_lba, total_blocks, entries_crc):
    first_usable = 2 + ENTRY_BLOCKS
    last_usable = total_blocks - 2 - ENTRY_BLOCKS
    header = bytearray(struct.pack("<8sIIIIQQQQ16sQIII", b"EFI PART", 0x00010000, 92, 0, 0, current, backup,
                                   first_usable, last_usable, DISK_GUID.bytes_le, entries_lba, ENTRY_COUNT, ENTRY_BYTES,
                                   entries_crc))
    struct.pack_into("<I", header, 16, zlib.crc32(header) & 0xFFFFFFFF)

    return bytes(header).ljust(BLOCK, b"\0")


def protective_mbr(total_blocks):
    mbr = bytearray(BLOCK)
    struct.pack_into("<B3sB3sII", mbr, 446, 0, b"\x00\x02\x00", 0xEE, b"\xff\xff\xff", 1,
                     min(total_blocks - 1, 0xFFFFFFFF))
    mbr[510:512] = b"\x55\xaa"

    return bytes(mbr)


def build_disk(disk_path, layout, total_blocks, image_dir):
    step("writing %s (%d GiB)" % (disk_path, total_blocks * BLOCK >> 30))
    temporary = disk_path + ".partial"
    if os.path.exists(temporary): os.remove(temporary)

    with open(temporary, "wb") as disk:
        disk.truncate(total_blocks * BLOCK)
        entries = gpt_entries(layout)
        entries_crc = zlib.crc32(entries) & 0xFFFFFFFF
        backup_entries = total_blocks - 1 - ENTRY_BLOCKS

        disk.seek(0)
        disk.write(protective_mbr(total_blocks))
        disk.write(gpt_header(1, total_blocks - 1, 2, total_blocks, entries_crc))
        disk.write(entries)
        disk.seek(backup_entries * BLOCK)
        disk.write(entries)
        disk.write(gpt_header(total_blocks - 1, 1, backup_entries, total_blocks, entries_crc))

        for partition in layout:
            if not partition["source"]: continue

            write_payload(disk, partition["start"], os.path.join(image_dir, partition["source"]))

    os.replace(temporary, disk_path)


def read_file(path):
    with open(path, "rb") as handle:
        return handle.read()


def decompress(data):
    if data[:2] == b"\x1f\x8b": return gzip.decompress(data)
    if data[:4] in (b"\x02\x21\x4c\x18", b"\x04\x22\x4d\x18"):
        return subprocess.run(["lz4", "-d", "-c", "-"], input=data, capture_output=True, check=True).stdout

    return data


def c_string(data):
    return data.split(b"\0")[0].decode()


def parse_boot_image(path):
    data = read_file(path)
    if data[:8] != b"ANDROID!": fail(path + " is not an android boot image")

    kernel_size, ramdisk_size, _, _ = struct.unpack_from("<IIII", data, 8)
    version = struct.unpack_from("<I", data, 40)[0]
    if version < 3: fail("%s has boot header version %d, expected 3 or 4" % (path, version))

    cmdline = c_string(data[44:44 + 1536])
    kernel_start = BLOCK
    ramdisk_start = kernel_start + align_up(kernel_size, BLOCK)

    return {"kernel": data[kernel_start:kernel_start + kernel_size],
            "ramdisk": data[ramdisk_start:ramdisk_start + ramdisk_size],
            "cmdline": cmdline}


def parse_vendor_boot(path):
    return parse_vendor_boot_bytes(read_file(path), path)


def parse_vendor_boot_bytes(data, source):
    if data[:8] != b"VNDRBOOT": fail(source + " is not a vendor boot image")

    version, page_size = struct.unpack_from("<II", data, 8)
    if version != 4: fail("vendor_boot header version %d, expected 4" % version)

    ramdisk_size = struct.unpack_from("<I", data, 24)[0]
    cmdline = c_string(data[28:28 + 2048])
    header_size, dtb_size = struct.unpack_from("<II", data, 2096)
    table_size, entry_count, entry_size, bootconfig_size = struct.unpack_from("<IIII", data, 2112)

    ramdisk_start = align_up(header_size, page_size)
    dtb_start = ramdisk_start + align_up(ramdisk_size, page_size)
    table_start = dtb_start + align_up(dtb_size, page_size)
    bootconfig_start = table_start + align_up(table_size, page_size)

    ramdisks = []

    for index in range(entry_count):
        base = table_start + index * entry_size
        size, offset, kind = struct.unpack_from("<III", data, base)
        name = c_string(data[base + 12:base + 44])
        start = ramdisk_start + offset
        ramdisks.append({"name": name, "type": kind, "data": data[start:start + size]})

    return {"cmdline": cmdline, "ramdisks": ramdisks, "dtb": data[dtb_start:dtb_start + dtb_size],
            "bootconfig": data[bootconfig_start:bootconfig_start + bootconfig_size]}


class Node:
    def __init__(self, name):
        self.name = name
        self.properties = {}
        self.children = []

    def child(self, name):
        for node in self.children:
            if node.name == name: return node

        return None

    def walk(self, path=""):
        here = path if path else "/"
        yield here, self

        for node in self.children:
            yield from node.walk(path + "/" + node.name)


def parse_fdt(data):
    magic, total, structure, strings, reserve, version, _, _, strings_size, structure_size = struct.unpack_from(">10I",
                                                                                                                data)
    if magic != FDT_MAGIC: fail("bad device tree magic")

    reservations = []
    position = reserve

    while True:
        address, size = struct.unpack_from(">QQ", data, position)
        position += 16
        if address == 0 and size == 0: break

        reservations.append((address, size))

    stack = []
    root = None
    position = structure

    while True:
        token = struct.unpack_from(">I", data, position)[0]
        position += 4

        if token == FDT_BEGIN_NODE:
            end = data.index(b"\0", position)
            node = Node(data[position:end].decode())
            position = align_up(end + 1, 4)
            if stack: stack[-1].children.append(node)
            else: root = node

            stack.append(node)
        elif token == FDT_END_NODE:
            stack.pop()
        elif token == FDT_PROP:
            length, name_offset = struct.unpack_from(">II", data, position)
            position += 8
            name_end = data.index(b"\0", strings + name_offset)
            name = data[strings + name_offset:name_end].decode()
            stack[-1].properties[name] = bytes(data[position:position + length])
            position = align_up(position + length, 4)
        elif token == FDT_NOP:
            continue
        elif token == FDT_END:
            break
        else:
            fail("bad device tree token %d" % token)

    return root, reservations


def serialise_fdt(root, reservations, boot_cpu):
    structure = bytearray()
    strings = bytearray()
    offsets = {}

    def emit(node):
        structure.extend(struct.pack(">I", FDT_BEGIN_NODE))
        structure.extend(node.name.encode() + b"\0")
        structure.extend(b"\0" * (align_up(len(structure), 4) - len(structure)))

        for name, value in node.properties.items():
            if name not in offsets:
                offsets[name] = len(strings)
                strings.extend(name.encode() + b"\0")

            structure.extend(struct.pack(">III", FDT_PROP, len(value), offsets[name]))
            structure.extend(value)
            structure.extend(b"\0" * (align_up(len(structure), 4) - len(structure)))

        for child in node.children:
            emit(child)

        structure.extend(struct.pack(">I", FDT_END_NODE))

    emit(root)
    structure.extend(struct.pack(">I", FDT_END))

    reserve = b"".join(struct.pack(">QQ", address, size) for address, size in reservations) + b"\0" * 16
    reserve_offset = 40
    structure_offset = align_up(reserve_offset + len(reserve), 8)
    strings_offset = structure_offset + len(structure)
    total = strings_offset + len(strings)
    header = struct.pack(">10I", FDT_MAGIC, total, structure_offset, strings_offset, reserve_offset, 17, 16, boot_cpu,
                         len(strings), len(structure))

    padding = b"\0" * (structure_offset - reserve_offset - len(reserve))

    return header + reserve + padding + bytes(structure) + bytes(strings)


def u32_list(value):
    return list(struct.unpack(">%dI" % (len(value) // 4), value))


def find_path(root, path):
    node = root

    for part in [segment for segment in path.split("/") if segment]:
        node = node.child(part)
        if node is None: return None

    return node


def max_phandle(root):
    highest = 0

    for _, node in root.walk():
        for key in ("phandle", "linux,phandle"):
            if key in node.properties: highest = max(highest, u32_list(node.properties[key])[0])

    return highest


def add_to_u32(value, offset, delta):
    current = struct.unpack_from(">I", value, offset)[0]

    return value[:offset] + struct.pack(">I", current + delta) + value[offset + 4:]


def apply_local_fixups(overlay_node, fixup_node, delta):
    for name, offsets in fixup_node.properties.items():
        value = overlay_node.properties[name]

        for offset in u32_list(offsets):
            value = add_to_u32(value, offset, delta)

        overlay_node.properties[name] = value

    for fixup_child in fixup_node.children:
        target = overlay_node.child(fixup_child.name)
        if target is None: fail("local fixup for missing node " + fixup_child.name)

        apply_local_fixups(target, fixup_child, delta)


def symbol_phandle(base, label):
    symbols = base.child("__symbols__")
    if symbols is None or label not in symbols.properties: fail("overlay references unknown label " + label)

    node = find_path(base, c_string(symbols.properties[label]))
    if node is None: fail("symbol %s points at a missing node" % label)
    if "phandle" not in node.properties: fail("symbol %s has no phandle" % label)

    return node.properties["phandle"]


def merge_node(target, source):
    for name, value in source.properties.items():
        target.properties[name] = value

    for child in source.children:
        existing = target.child(child.name)

        if existing is None:
            existing = Node(child.name)
            target.children.append(existing)

        merge_node(existing, child)


def apply_overlay(base, overlay):
    delta = max_phandle(base)

    for _, node in overlay.walk():
        for key in ("phandle", "linux,phandle"):
            if key in node.properties: node.properties[key] = add_to_u32(node.properties[key], 0, delta)

    local = overlay.child("__local_fixups__")
    if local: apply_local_fixups(overlay, local, delta)

    fixups = overlay.child("__fixups__")

    if fixups:
        for label, references in fixups.properties.items():
            phandle = symbol_phandle(base, label)

            for reference in [item for item in references.split(b"\0") if item]:
                path, name, offset = reference.decode().rsplit(":", 2)
                node = find_path(overlay, path)
                if node is None: fail("fixup for missing path " + path)

                value = node.properties[name]
                offset = int(offset)
                node.properties[name] = value[:offset] + phandle + value[offset + 4:]

    targets = {}

    for fragment in overlay.children:
        content = fragment.child("__overlay__")
        if content is None: continue

        if "target-path" in fragment.properties:
            target_path = c_string(fragment.properties["target-path"])
        elif "target" in fragment.properties:
            wanted = fragment.properties["target"]
            target_path = next((path for path, node in base.walk() if node.properties.get("phandle") == wanted), None)
            if target_path is None: fail("fragment %s targets an unknown phandle" % fragment.name)
        else:
            fail("fragment %s has no target" % fragment.name)

        target = find_path(base, target_path)
        if target is None: fail("fragment %s targets missing %s" % (fragment.name, target_path))

        merge_node(target, content)
        targets["/" + fragment.name + "/__overlay__"] = target_path.rstrip("/")

    overlay_symbols = overlay.child("__symbols__")

    if overlay_symbols:
        base_symbols = base.child("__symbols__")

        if base_symbols is None:
            base_symbols = Node("__symbols__")
            base.children.append(base_symbols)

        for label, value in overlay_symbols.properties.items():
            path = c_string(value)

            for prefix, target_path in targets.items():
                if path == prefix or path.startswith(prefix + "/"):
                    base_symbols.properties[label] = (target_path + path[len(prefix):]).encode() + b"\0"
                    break


def split_fdts(blob):
    trees = []
    position = 0

    while position + 8 <= len(blob):
        magic, total = struct.unpack_from(">II", blob, position)
        if magic != FDT_MAGIC: break

        trees.append(blob[position:position + total])
        position = align_up(position + total, 4)

    return trees


def describe_tree(root):
    model = c_string(root.properties.get("model", b"?"))
    msm_id = tuple(u32_list(root.properties["qcom,msm-id"])) if "qcom,msm-id" in root.properties else ()

    return model, msm_id


def select_base_dtb(blob):
    chosen = None

    for data in split_fdts(blob):
        root, reservations = parse_fdt(data)
        model, msm_id = describe_tree(root)
        print("    base dtb: %s msm-id %s" % (model, " ".join("0x%x" % value for value in msm_id)))
        if msm_id[:2] == KALAMA_V2_MSM_ID and chosen is None: chosen = (root, reservations, data)

    if chosen is None: fail("vendor_boot has no Kalama v2 device tree")

    return chosen


def inspect_firmware(zip_path):
    """Read the vendor DTBs without extracting the multi-gigabyte AP archive."""
    with zipfile.ZipFile(zip_path) as package:
        archives = [name for name in package.namelist()
                    if os.path.basename(name).startswith("AP_") and name.endswith(".tar.md5")]
        if len(archives) != 1:
            fail("expected one AP_*.tar.md5 in the zip, found %d" % len(archives))

        with package.open(archives[0]) as stream, tarfile.open(fileobj=stream, mode="r|") as archive:
            for member in archive:
                if not member.isfile(): continue
                name = os.path.basename(member.name)
                if name not in ("vendor_boot.img", "vendor_boot.img.lz4"): continue

                with archive.extractfile(member) as image:
                    data = image.read()
                if name.endswith(".lz4"): data = decompress(data)
                vendor = parse_vendor_boot_bytes(data, member.name)
                trees = []
                for tree_data in split_fdts(vendor["dtb"]):
                    root, _ = parse_fdt(tree_data)
                    model, msm_id = describe_tree(root)
                    compatible = [value.decode() for value in root.properties.get("compatible", b"").split(b"\0")
                                  if value]
                    trees.append({"model": model, "msm_id": list(msm_id), "compatible": compatible})

                if not trees: fail("vendor_boot contains no device trees")
                return {"firmware": os.path.basename(zip_path), "ap_archive": archives[0],
                        "emulator_model": "SM-S916B (dm2q), SM8550 / Kalama v2",
                        "soc_compatible": any(tuple(tree["msm_id"][:2]) == KALAMA_V2_MSM_ID for tree in trees),
                        "device_trees": trees}

    fail("AP archive contains no vendor_boot.img or vendor_boot.img.lz4")


def require_compatible_firmware(report):
    if report["soc_compatible"]: return
    found = "; ".join("%s (msm-id %s)" % (tree["model"], " ".join(hex(value) for value in tree["msm_id"]))
                      for tree in report["device_trees"])
    fail("unsupported firmware platform: %s. This emulator models %s. "
         "A hardware port is required to boot this firmware; no disk image was created."
         % (found, report["emulator_model"]))


def parse_dtbo(path):
    data = read_file(path)
    magic, _, _, entry_size, entry_count, entries_offset = struct.unpack_from(">6I", data)
    if magic != DTBO_MAGIC: fail(path + " is not a dtbo image")

    overlays = []

    for index in range(entry_count):
        size, offset, ident, revision = struct.unpack_from(">IIII", data, entries_offset + index * entry_size)
        tree, _ = parse_fdt(data[offset:offset + size])
        hw_start = u32_list(tree.properties["dtbo-hw_rev"])[0] if "dtbo-hw_rev" in tree.properties else None
        hw_end = u32_list(tree.properties["dtbo-hw_rev_end"])[0] if "dtbo-hw_rev_end" in tree.properties else None
        model = c_string(tree.properties.get("model", b"?"))
        overlays.append({"index": index, "id": ident, "rev": revision, "tree": tree, "model": model,
                         "hw_start": hw_start, "hw_end": hw_end})

    return overlays


def select_overlay(overlays, board_revision):
    for overlay in overlays:
        print("    overlay %d: %s hw_rev %s-%s" % (overlay["index"], overlay["model"], overlay["hw_start"], overlay["hw_end"]))

    for overlay in overlays:
        if overlay["hw_start"] is None or overlay["hw_end"] is None: continue
        if overlay["hw_start"] <= board_revision <= overlay["hw_end"]: return overlay

    fail("no dtbo overlay covers board revision %d" % board_revision)


def bootconfig_block(text):
    checksum = sum(text) & 0xFFFFFFFF

    return text + struct.pack("<II", len(text), checksum) + BOOTCONFIG_MAGIC


def efs_partition_from_ramdisk(data):
    for name in ("first_stage_ramdisk/fstab.qcom", "fstab.qcom"):
        result = subprocess.run(["tar", "-xOf", "-", name], input=data, capture_output=True)
        if result.returncode != 0: continue
        for line in result.stdout.decode(errors="replace").splitlines():
            fields = line.split()
            if len(fields) < 3 or fields[0].startswith("#") or fields[1] != "/efs": continue
            partition = fields[0].rsplit("/", 1)[-1]
            if partition in ("efs", "sec_efs"): return partition
    return None


def build_boot_inputs(image_dir, output_dir, board_revision):
    step("building kernel, ramdisk, device tree and command line")
    boot = parse_boot_image(os.path.join(image_dir, "boot.img"))
    init_boot = parse_boot_image(os.path.join(image_dir, "init_boot.img"))
    vendor = parse_vendor_boot(os.path.join(image_dir, "vendor_boot.img"))

    kernel = decompress(boot["kernel"])
    if kernel[56:60] != b"ARM\x64": fail("boot.img kernel is not an arm64 Image")

    ramdisk = bytearray()
    efs_partition = None

    for entry in vendor["ramdisks"]:
        print("    vendor ramdisk %s type %d (%d bytes)" % (entry["name"] or "-", entry["type"], len(entry["data"])))
        if entry["type"] == RAMDISK_TYPE_RECOVERY: continue

        data = decompress(entry["data"])
        efs_partition = efs_partition or efs_partition_from_ramdisk(data)
        ramdisk.extend(data)

    ramdisk.extend(decompress(init_boot["ramdisk"]))
    if vendor["bootconfig"]: ramdisk.extend(bootconfig_block(vendor["bootconfig"]))

    base, reservations, base_data = select_base_dtb(vendor["dtb"])
    overlay = select_overlay(parse_dtbo(os.path.join(image_dir, "dtbo.img")), board_revision)
    print("    using overlay %d (%s)" % (overlay["index"], overlay["model"]))
    apply_overlay(base, overlay["tree"])
    boot_cpu = struct.unpack_from(">I", base_data, 28)[0]
    dtb = serialise_fdt(base, reservations, boot_cpu)

    chosen = base.child("chosen")
    dtb_bootargs = c_string(chosen.properties.get("bootargs", b"")) if chosen else ""
    parts = [dtb_bootargs, vendor["cmdline"], boot["cmdline"], EMULATOR_BOOT_ARGS]
    cmdline = " ".join(part.strip() for part in parts if part.strip())

    outputs = {"Image": kernel, "ramdisk.cpio": bytes(ramdisk), "dtb-dm2q.dtb": dtb, "cmdline": (cmdline + "\n").encode()}

    for name, data in outputs.items():
        with open(os.path.join(output_dir, name), "wb") as handle:
            handle.write(data)

    return {"dtb_bootargs": dtb_bootargs, "vendor_cmdline": vendor["cmdline"], "boot_cmdline": boot["cmdline"],
            "overlay": overlay["model"], "board_revision": board_revision, "efs_partition": efs_partition or "efs"}


def main():
    parser = argparse.ArgumentParser(description="Turn a Samsung SM-S916B firmware zip into dm2q-emu boot inputs and a disk")
    parser.add_argument("zip", help="SAMFW firmware zip")
    parser.add_argument("output", nargs="?", help="directory for Image, ramdisk.cpio, dtb-dm2q.dtb, cmdline and disk.img")
    parser.add_argument("--inspect", action="store_true", help="print firmware platform metadata as JSON without creating files")
    parser.add_argument("--work", help="scratch directory for unpacked archives (default: next to the zip)")
    parser.add_argument("--board-revision", type=int, default=13, help="board revision used to pick the dtbo overlay")
    parser.add_argument("--keep-work", action="store_true", help="keep the unpacked archives and images afterwards")
    arguments = parser.parse_args()

    if not arguments.inspect and not arguments.output:
        parser.error("output is required unless --inspect is used")
    if not shutil.which("lz4"): fail("lz4 is required (brew install lz4)")
    if not os.path.isfile(arguments.zip): fail("no such file " + arguments.zip)

    if not arguments.inspect: step("checking firmware platform before extraction")
    report = inspect_firmware(arguments.zip)
    if arguments.inspect:
        print(json.dumps(report, indent=2))
        return
    require_compatible_firmware(report)

    build = os.path.basename(arguments.zip)[:-4]
    work = arguments.work or os.path.join(os.path.dirname(os.path.abspath(arguments.zip)), "work-" + build)
    tar_dir = os.path.join(work, "tars")
    image_dir = os.path.join(work, "images")
    os.makedirs(arguments.output, exist_ok=True)

    unpack_zip(arguments.zip, tar_dir)
    extraction = extract_all(tar_dir, image_dir)
    pit_name, pit_entries = read_pit(image_dir)
    layout, total_blocks = plan_layout(pit_entries, image_dir)
    build_disk(os.path.join(arguments.output, "disk.img"), layout, total_blocks, image_dir)
    boot = build_boot_inputs(image_dir, arguments.output, arguments.board_revision)

    with open(os.path.join(arguments.output, "extraction.json"), "w") as handle:
        json.dump(extraction, handle, indent=2)

    with open(os.path.join(arguments.output, "layout.json"), "w") as handle:
        json.dump({"pit": pit_name, "blocks": total_blocks, "partitions": layout}, handle, indent=2)

    with open(os.path.join(arguments.output, "boot.json"), "w") as handle:
        json.dump(boot, handle, indent=2)

    with open(os.path.join(arguments.output, "SHA256SUMS"), "w") as handle:
        for name in ("Image", "ramdisk.cpio", "dtb-dm2q.dtb", "cmdline"):
            handle.write("%s  %s\n" % (sha256_file(os.path.join(arguments.output, name)), name))

    if not arguments.keep_work: shutil.rmtree(work)

    step("done: %s" % arguments.output)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, struct.error, zipfile.BadZipFile, tarfile.TarError,
            subprocess.CalledProcessError) as error:
        fail(str(error))
