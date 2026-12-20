#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
firmware=boot-inputs/stock
if [ "${1:-}" = "--firmware" ]; then
    firmware="${2:?--firmware needs a directory}"
    shift 2
fi
for input in Image dtb-dm2q.dtb ramdisk.cpio disk.img cmdline; do
    if [ ! -f "$firmware/$input" ]; then
        echo "Missing $firmware/$input (build it with python3 tools/build-firmware.py ZIP $firmware)" >&2
        exit 1
    fi
done
if [ ! -x build-macos/dm2q-emu ]; then
    echo 'Build first with sh tools/macos/build.sh' >&2
    exit 1
fi
mkdir -p run-macos
disk="run-macos/$(basename "$firmware")-disk.img"
if [ ! -f "$disk" ]; then
    cp -c "$firmware/disk.img" "$disk"
fi
capture=""
if [ "${DM2Q_CAPTURE:-0}" = 1 ]; then
    capture="--display-out run-macos/$(basename "$firmware")-frames"
fi
keybox="${DM2Q_KEYBOX:-tools/macos/aosp-keybox.xml}"
DM2Q_GPU_BACKEND="${DM2Q_GPU_BACKEND:-metal}"
export DM2Q_GPU_BACKEND
# Start with a virtual host attached; dm2q-ctl.py can unplug/replug the cable.
DM2Q_USB_CABLE_ATTACHED="${DM2Q_USB_CABLE_ATTACHED:-1}"
export DM2Q_USB_CABLE_ATTACHED
if [ -z "${DM2Q_EFS_PARTITION:-}" ] && [ -f "$firmware/boot.json" ]; then
    DM2Q_EFS_PARTITION="$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1])).get("efs_partition", "efs"))' "$firmware/boot.json")"
    export DM2Q_EFS_PARTITION
fi
exec build-macos/dm2q-emu --backend hvf --display window --samsung-rkp --arm32 --cores 8 \
    --kernel "$firmware/Image" --dtb "$firmware/dtb-dm2q.dtb" \
    --initrd "$firmware/ramdisk.cpio" --disk "$disk" --keybox "$keybox" \
    --append "$(cat "$firmware/cmdline")" \
    --control-socket "run-macos/$(basename "$firmware").sock" \
    $capture "$@"
