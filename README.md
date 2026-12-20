# Samsung-Phone-Emulator

This project is an emulator for the Samsung Galaxy S23 (SM-S916B, codename `dm2q`)
which has a Qualcomm Snapdragon 8 Gen 2 (SM8550, "Kalama").

This emulator runs on Apple silicon Macs (arm64) and runs the unmodified stock firmware.
It specifically does not modify the rom and rather emulates every needed hardware device.

## Highlights

- Arm64 emulation runs natively through hypervisor.framework. 32 bit parts of the os
  run through an interpreter. Another software interpreter handles EL3/secure code
  for the boot chain. (only for testing)
- Runs the stock firmware without any modifications.
- MDSS/DSI command-mode pipeline with the S6E3FAC panel
  (1080×2340, 120 Hz), UBWC scanout, partial updates and tear-check timing.
- Adreno 740 model (PM4/CP, ir3 shaders, GMEM/sysmem, MSAA, UBWC,
  ASTC) with a software reference rasteriser and a Metal backend. Vulkan and
  GLES both work in the guest.
- UFS with inline crypto engine (ICE) and file based encryption.
- Emulated QTEE with Samsung KeyMint, the `keymaster64`
  StrongBox app on the secure processor (SPU), Weaver on the eSE, key
  attestation, device-ID attestation, and a verified-boot root of trust.
  `--lock-state locked` (default) boots green/locked with the real vbmeta
  digest.
- GLINK, FastRPC and remote processor lifecycle for ADSP/CDSP/SLPI,
  enough for the Samsung camera provider to enumerate all four cameras.
- Touchscreen, buttons, and a sensor hub
  (accelerometer, gyroscope, magnetometer, pressure, light/proximity, hall,
  grip) controlled through a control socket.
- DWC3 controller, MAX77705 Type-C and an emulated USB host, so
  Android's own "Allow USB debugging?" flow works and `adb` connects from the
  Mac.
- Snapshots to save and resume a running machine.

## Requirements

- A Mac with Apple silicon 16 GB RAM or more
- Xcode command-line tools, CMake 3.20+ and Ninja
- Python 3 (for the firmware builder and control tool)
- A stock firmware package for the SM-S916B (not included, see below)

## Build

```sh
sh tools/macos/build.sh
```

This configures `build-macos/`, builds `dm2q-emu` and signs it with the
Hypervisor entitlement.

## Firmware

Firmware support is limited to the SM-S916B / SM8550 (Kalama v2). Other
Samsung models need their own hardware implementation. In particular, the
SM-F7210 B4Q firmware contains Cape/Waipio device trees and cannot currently
boot Android on this emulator. See [the F7210 diagnostic results](docs/F7210-compatibility.md).

Inspect a package without extracting it or creating a disk image:

```sh
python3 tools/build-firmware.py PATH/TO/FIRMWARE.zip --inspect
```

The JSON field `soc_compatible` only checks the SoC device tree, not whether
Android can boot. Normal builds reject an incompatible SoC before writing
any output files.

No Samsung or Qualcomm firmware is distributed with this project. Build the
boot inputs from your own copy of a stock firmware package (the `BL_`, `AP_`,
`CP_` and `CSC_` archives):

```sh
python3 tools/build-firmware.py PATH/TO/FIRMWARE.zip boot-inputs/MYFIRMWARE
```

This extracts `Image`, `dtb-dm2q.dtb`, `ramdisk.cpio`, `cmdline` and a GPT
`disk.img` into the directory. The inputs are never written to afterwards.

## Run

```sh
sh tools/macos/run-stock.sh --firmware boot-inputs/MYFIRMWARE
```

The launcher makes an APFS copy-on-write working disk in `run-macos/` on first
launch and reuses it afterwards. Extra arguments are passed to the emulator,
for example `--display headless --run-seconds 120` or
`--lock-state unlocked`.

Environment variables:

| Variable | Effect |
| --- | --- |
| `DM2Q_GPU_BACKEND` | `metal` (default) or `software` |
| `DM2Q_KEYBOX` | attestation keybox XML (default `tools/macos/aosp-keybox.xml`) |
| `DM2Q_CAPTURE=1` | also write frames as PNG to `run-macos/` |
| `DM2Q_EFS_PARTITION` | factory-data partition (`efs` or `sec_efs`); normally selected from the firmware's fstab by the builder |
| `DM2Q_USB_CABLE_ATTACHED` | `1` (launcher default) attaches the virtual USB host; `0` starts detached |
| `DM2Q_TRACE_GUEST_LOG=1` | optionally include selected guest storage and Android activity logs in host output |
| `DM2Q_TRACE_USB=1` | log selected USB controller register changes for diagnostics |

The working disk keeps sidecar files next to it (`.efs-overlay`, `.k250a`,
`.hwvault`) that hold the factory efs data and secure-element state. Copy them
together with the disk image.

Local verification with SM-S916B build `S916BXXSAGZK4` has completed stock
Recovery storage initialization and first-time setup, and reached the One UI
home screen. See [the run report](docs/S916BXXSAGZK4-run.md) for the storage
fix, launch instructions, verification and remaining hardware limitations.

### Controlling a running emulator

```sh
python3 tools/dm2q-ctl.py --pwbtn --sleep 1000 --swipe 540 2000 540 600
python3 tools/dm2q-ctl.py --screenshot
python3 tools/dm2q-ctl.py --sensor accel 0 9.81 0
python3 tools/dm2q-ctl.py --snapshot run-macos/my.snap
python3 tools/dm2q-ctl.py --stats
```

Touch screen and keyboard controls also work.

### adb

In Settings, enable Developer options by tapping the build number seven times,
then enable USB debugging. If Samsung Auto Blocker prevents it, turn off Auto
Blocker under Security and privacy first. Unlock the screen and accept the
"Allow USB debugging?" computer authorization prompt.

The virtual USB host normally registers the device as `emulator-5554`:

```sh
adb devices -l
adb -s emulator-5554 shell
```

Use the emulator serial shown by `adb devices -l` if another instance uses that
port. If automatic registration is unavailable, connect to the bridge with
`adb connect 127.0.0.1:5555` and use `-s 127.0.0.1:5555`; use one transport at
a time. The bridge forwards the guest's USB ADB protocol with normal device
authorization.

### Wi-Fi internet access

In Settings → Connections → Wi-Fi, select the built-in open network
`EmulatorWiFi`. Guest traffic is forwarded through the Mac's network.
The saved network reconnects automatically after Wi-Fi is toggled or the
emulator is restarted. It uses `10.0.2.15/24`, gateway `10.0.2.2`, and virtual
DNS server `10.0.2.3`.

With an authorized ADB connection, the same setup can be performed with:

```sh
adb -s emulator-5554 shell cmd wifi connect-network EmulatorWiFi open
adb -s emulator-5554 shell cmd wifi status
```

The supplied S916B build has been checked with DNS resolution, HTTPS requests,
Android network validation and Chrome page loading; see the run report.

## Status

Working: boot to home screen, setup wizard, display and touch, GPU (Vulkan and
GLES), video decode, audio output path, storage encryption, lockscreen
credentials, KeyMint/StrongBox key attestation, USB adb, Wi-Fi internet through
`EmulatorWiFi`, camera enumeration,
sensors, vibrator, thermal, snapshots.

Not yet emulated or incomplete:

- Cellular modem (no SIM, IMEI, calls or data)
- NFC, GNSS, fingerprint sensor
- Camera capture pipeline and preview
- Widevine L1 (playback is L3)
- Hexagon code on the DSPs (DSP skeleton libraries are not executed)
- Some Samsung-specific sensors (step counter, etc.)

The bundled keybox is the public AOSP software attestation key, so attestation
chains end at the AOSP test root. Any keybox works.

## Disclaimer

This project is not affiliated with Samsung, Qualcomm or Google. Trademarks
belong to their owners. You need your own legally obtained firmware to use it.

## Contact

- [GitHub Issues](https://github.com/reveny/Samsung-Phone-Emulator/issues)
- Email: contact@reveny.me
- Telegram Contact: https://t.me/revenyy
- Telegram Group: https://t.me/reveny1
- Twitter/X: https://x.com/whereisreveny
