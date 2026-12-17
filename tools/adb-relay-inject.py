#!/usr/bin/env python3
import os
import struct
import subprocess
import sys
import tempfile

SECTOR_CANDIDATES = (4096, 512)

GPT_SIGNATURE = b"EFI PART"

LP_GEOMETRY_MAGIC = 0x616C4467
LP_METADATA_MAGIC = 0x414C5030
LP_PARTITION_RESERVED_BYTES = 4096
LP_METADATA_GEOMETRY_SIZE = 4096
LP_SECTOR_SIZE = 512
LP_TARGET_TYPE_LINEAR = 0

EXT4_MAGIC = 0xEF53

SUPER_PARTITION = "super"
SYSTEM_PARTITION_NAMES = ("system_a", "system")

RELAY_RC_PATH = "/system/etc/init/adbpipe.rc"
RELAY_SCRIPT_PATH = "/system/bin/adbpipe.sh"
RELAY_KEYS_PATH = "/system/etc/adb_keys"

RELAY_RC = """\
# adb transport relay, added by tools/adb-relay-inject.py. Debug instrument only.
service adbpipe /system/bin/sh /system/bin/adbpipe.sh
    class main
    user root
    group root shell log inet
    disabled
    seclabel u:r:su:s0

on post-fs-data
    start adbpipe

on boot
    start adbpipe
"""

RELAY_SCRIPT = """\
#!/system/bin/sh
log() { echo "<3>adbpipe: $1" > /dev/kmsg 2>/dev/null; }

log "relay service started"
setprop service.adb.tcp.port 5555

(
    i=0
    while [ $i -lt 240 ]; do
        if [ -d /data/misc ]; then
            mkdir -p /data/misc/adb 2>/dev/null
            if [ -s /system/etc/adb_keys ]; then
                cat /system/etc/adb_keys > /data/misc/adb/adb_keys 2>/dev/null
                chmod 640 /data/misc/adb/adb_keys 2>/dev/null
                chown 1000:2000 /data/misc/adb/adb_keys 2>/dev/null
                log "host key installed"
            fi
            setprop service.adb.tcp.port 5555
            setprop ctl.restart adbd
            log "adbd restarted for tcp 5555"
            break
        fi
        sleep 2
        i=$((i+1))
    done
) &

i=0
while [ $i -lt 120 ] && [ ! -c /dev/ttyHS2 ]; do
    sleep 1
    i=$((i+1))
done

if [ ! -c /dev/ttyHS2 ]; then
    log "FATAL /dev/ttyHS2 never appeared, is the emulator running with --adb"
    exit 1
fi

chmod 666 /dev/ttyHS2 2>/dev/null
stty -F /dev/ttyHS2 raw -echo 2>/dev/null
log "relay running on /dev/ttyHS2"

while true; do
    nc 127.0.0.1 5555 < /dev/ttyHS2 > /dev/ttyHS2 2>/dev/null
    sleep 1
done
"""


def fail(message):
    sys.stderr.write("adb-relay-inject: %s\n" % message)
    raise SystemExit(1)


def read_at(handle, offset, length):
    handle.seek(offset)
    data = handle.read(length)
    if len(data) != length:
        fail("short read of %d bytes at offset %d" % (length, offset))
    return data


def find_gpt_sector_size(handle):
    for sector in SECTOR_CANDIDATES:
        if read_at(handle, sector, 8) == GPT_SIGNATURE:
            return sector
    fail("no GPT header at any of %s, this does not look like the guest disk" % (SECTOR_CANDIDATES,))


def read_partitions(handle):
    sector = find_gpt_sector_size(handle)
    header = read_at(handle, sector, 92)
    entry_lba = struct.unpack_from("<Q", header, 72)[0]
    entry_count = struct.unpack_from("<I", header, 80)[0]
    entry_size = struct.unpack_from("<I", header, 84)[0]

    if entry_count == 0 or entry_count > 4096 or entry_size < 128:
        fail("GPT entry array looks wrong: %d entries of %d bytes" % (entry_count, entry_size))

    table = read_at(handle, entry_lba * sector, entry_count * entry_size)
    partitions = {}

    for index in range(entry_count):
        entry = table[index * entry_size:(index + 1) * entry_size]
        if entry[0:16] == b"\0" * 16:
            continue
        first, last = struct.unpack_from("<QQ", entry, 32)
        name = entry[56:128].decode("utf-16-le").rstrip("\0")
        if not name:
            continue
        partitions[name] = (first * sector, (last - first + 1) * sector)

    return sector, partitions


def read_lp_extent(handle, super_offset):
    geometry = read_at(handle, super_offset + LP_PARTITION_RESERVED_BYTES, LP_METADATA_GEOMETRY_SIZE)

    if struct.unpack_from("<I", geometry, 0)[0] != LP_GEOMETRY_MAGIC:
        fail("no liblp geometry in the super partition")

    metadata_max_size, slot_count = struct.unpack_from("<II", geometry, 40)

    if slot_count == 0:
        fail("the liblp geometry declares no metadata slots")

    base = super_offset + LP_PARTITION_RESERVED_BYTES + LP_METADATA_GEOMETRY_SIZE * 2
    header = read_at(handle, base, 128)

    if struct.unpack_from("<I", header, 0)[0] != LP_METADATA_MAGIC:
        fail("no liblp metadata header in the super partition")

    header_size = struct.unpack_from("<I", header, 8)[0]
    tables_size = struct.unpack_from("<I", header, 44)[0]
    part_offset, part_count, part_entry = struct.unpack_from("<III", header, 80)
    extent_offset, extent_count, extent_entry = struct.unpack_from("<III", header, 92)

    if header_size < 128 or tables_size == 0 or header_size + tables_size > metadata_max_size:
        fail("the liblp metadata header is not sane: header %d tables %d max %d"
             % (header_size, tables_size, metadata_max_size))

    tables = read_at(handle, base + header_size, tables_size)

    for index in range(part_count):
        entry = tables[part_offset + index * part_entry:part_offset + (index + 1) * part_entry]
        name = entry[0:36].decode("utf-8").rstrip("\0")
        if name not in SYSTEM_PARTITION_NAMES:
            continue

        first_extent, num_extents = struct.unpack_from("<II", entry, 40)

        if num_extents != 1:
            fail("the %s partition has %d extents, this tool only handles one" % (name, num_extents))

        extent = tables[extent_offset + first_extent * extent_entry:
                        extent_offset + (first_extent + 1) * extent_entry]
        num_sectors, target_type, target_data = struct.unpack_from("<QIQ", extent, 0)

        if target_type != LP_TARGET_TYPE_LINEAR:
            fail("the %s extent is not linear" % name)

        return name, super_offset + target_data * LP_SECTOR_SIZE, num_sectors * LP_SECTOR_SIZE

    fail("no %s partition inside super" % " or ".join(SYSTEM_PARTITION_NAMES))


def check_ext4(handle, offset):
    superblock = read_at(handle, offset + 1024, 1024)
    magic = struct.unpack_from("<H", superblock, 0x38)[0]

    if magic != EXT4_MAGIC:
        fail("no ext4 superblock at offset %d (magic 0x%x)" % (offset, magic))

    block_size = 1024 << struct.unpack_from("<I", superblock, 0x18)[0]
    block_count = struct.unpack_from("<I", superblock, 0x04)[0]

    return block_size * block_count


def debugfs(image, command, writable):
    arguments = ["debugfs"]
    if writable:
        arguments.append("-w")
    arguments += ["-R", command, image]
    result = subprocess.run(arguments, capture_output=True, text=True)
    return result.returncode, result.stdout + result.stderr


def host_key():
    home = os.environ.get("HOME", "")
    path = os.environ.get("DM2Q_ADB_PUBLIC_KEY", os.path.join(home, ".android", "adbkey.pub"))

    if not home or not os.path.isfile(path):
        return None, path

    with open(path, "rb") as handle:
        return handle.read(), path


def write_file(image, local, guest):
    debugfs(image, "rm %s" % guest, True)
    code, output = debugfs(image, "write %s %s" % (local, guest), True)

    if code != 0:
        fail("debugfs refused to write %s: %s" % (guest, output.strip()))

    code, output = debugfs(image, "stat %s" % guest, False)

    if code != 0:
        fail("%s is not there after writing it: %s" % (guest, output.strip()))


def copy_range(source, destination, source_offset, destination_offset, length, create):
    with open(source, "rb") as src, open(destination, "wb" if create else "r+b") as dst:
        src.seek(source_offset)
        dst.seek(destination_offset)
        while length:
            chunk = src.read(min(length, 8 << 20))
            if not chunk:
                fail("short read copying guest filesystem")
            dst.write(chunk)
            length -= len(chunk)
        dst.flush()
        os.fsync(dst.fileno())


def main():
    if len(sys.argv) < 2:
        fail("usage: adb-relay-inject.py <disk-clone.img> [--remove]")

    disk = sys.argv[1]
    remove = "--remove" in sys.argv[2:]

    if not os.path.isfile(disk):
        fail("%s is not a file" % disk)

    real = os.path.realpath(disk)

    if "pristine" in os.path.basename(real) or os.path.basename(real) == "sda-pit.img":
        fail("%s looks like a shared image, clone it first with cp --reflink=always" % real)

    with open(disk, "rb") as handle:
        sector, partitions = read_partitions(handle)

        if SUPER_PARTITION not in partitions:
            fail("no %s partition in the GPT" % SUPER_PARTITION)

        super_offset, super_size = partitions[SUPER_PARTITION]
        name, fs_offset, fs_size = read_lp_extent(handle, super_offset)
        declared = check_ext4(handle, fs_offset)

    print("gpt sector size %d, super at %d (%d bytes)" % (sector, super_offset, super_size))
    print("%s at %d (%d bytes in the slot, %d declared by the superblock)" % (name, fs_offset, fs_size, declared))

    if declared > fs_size:
        fail("the ext4 superblock declares more bytes than the liblp extent holds")

    scratch = tempfile.mkdtemp(prefix="adbpipe-", dir=os.path.dirname(real) or ".")
    image = os.path.join(scratch, "system.img")

    try:
        copy_range(disk, image, fs_offset, 0, declared, True)

        if fs_offset % (1 << 20) != 0:
            fail("the system filesystem does not start on a mebibyte boundary")

        if remove:
            for path in (RELAY_RC_PATH, RELAY_SCRIPT_PATH, RELAY_KEYS_PATH):
                debugfs(image, "rm %s" % path, True)
            print("removed the relay")
        else:
            rc = os.path.join(scratch, "adbpipe.rc")
            script = os.path.join(scratch, "adbpipe.sh")

            with open(rc, "w") as handle:
                handle.write(RELAY_RC)
                if "--console" in sys.argv[2:]:
                    handle.write("\nservice dm2q-console /system/bin/sh\n"
                                 "    console ttyHS1\n    user root\n    group root shell log inet\n"
                                 "    seclabel u:r:su:s0\n    disabled\n"
                                 "\non boot\n    start dm2q-console\n")

            with open(script, "w") as handle:
                handle.write(RELAY_SCRIPT)

            write_file(image, rc, RELAY_RC_PATH)
            write_file(image, script, RELAY_SCRIPT_PATH)

            code, _ = debugfs(image, "sif %s mode 0100755" % RELAY_SCRIPT_PATH, True)

            if code != 0:
                fail("could not mark %s executable" % RELAY_SCRIPT_PATH)

            key, key_path = host_key()

            if key is None:
                print("no host key at %s, adb will rely on ro.adb.secure=0 alone" % key_path)
            else:
                keys = os.path.join(scratch, "adb_keys")
                with open(keys, "wb") as handle:
                    handle.write(key)
                write_file(image, keys, RELAY_KEYS_PATH)
                print("installed the host key from %s" % key_path)

            print("added %s, %s and the key" % (RELAY_RC_PATH, RELAY_SCRIPT_PATH))

        copy_range(image, disk, 0, fs_offset, declared, False)

    finally:
        for entry in os.listdir(scratch):
            os.unlink(os.path.join(scratch, entry))
        os.rmdir(scratch)

    print("done: %s" % disk)


if __name__ == "__main__":
    main()
