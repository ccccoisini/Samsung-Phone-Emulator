# SM-S916B S916BXXSAGZK4 run

The supplied `SAMFW.COM_SM-S916B_BTB_S916BXXSAGZK4_fac.zip` passes the
Kalama v2 platform check. BL, AP, CP and CSC MD5 verification and boot-input
generation completed successfully. Its kernel identifies itself as
`5.15.197-android13-8-34343818-abS916BXXSAGZK4`. The selected device tree is
`Samsung DM2Q PROJECT (board-id,13)`.

**The stock firmware has completed first-time setup and reached the One UI
home screen at 1080 × 2340.** The Android activity log confirms
`com.sec.android.app.launcher/.activities.LauncherActivity` was displayed.
The storage fix survived a region-selection reboot during setup and a cold
start after setup. The cold start loaded the existing encryption policies,
started the launcher directly and reached `sys.boot_completed` again.

Run from the repository root:

```sh
sh tools/macos/build.sh
sh tools/macos/run-stock.sh --firmware boot-inputs/S916BXXSAGZK4
```

The launcher reuses `run-macos/S916BXXSAGZK4-disk.img`. Keep its
`.efs-overlay`, `.hwvault` and `.k250a` sidecars together with it; these files
contain persistent factory and secure-element state used by the encrypted
volume. The original ZIP and `boot-inputs/S916BXXSAGZK4/disk.img` are preserved.
APFS backups are in `run-macos/S916BXXSAGZK4/before-storage-init/`,
`data-debug-baseline/` and `after-setup/`. The last directory contains the
initialized disk and all three sidecars after first-time setup.

## Data/metadata mount fix

A new working disk initially has no metadata-encryption key. Its first normal
boot called `cryptfs mountFstab ... /data false`, failed to read the key, and
requested Recovery's standard `--prompt_and_wipe_data` flow.

Recovery could not initialize storage because it lost the vendor bootconfig:
`ro.hardware` became `unknown`, so init did not import `init.recovery.qcom.rc`.
That board-specific init file creates `/dev/block/bootdevice`; without it,
Recovery reported missing partition aliases.

`Machine::Initialise` now appends the normal input ramdisk's bootconfig block
when a legacy recovery ramdisk has none, preserves a recovery ramdisk's own
bootconfig when present, and supplies `androidboot.mode=recovery`. Recovery
then identifies the board as `qcom`, creates the partition aliases, and accepts
volume and power input.

On the backed-up, newly created emulator working disk, stock Recovery's
**Factory data reset** completed formatting `/data`, `/cache` and `/metadata`,
then rebooted automatically. The next normal boot created its storage keys,
initialized metadata encryption and mounted F2FS:

```text
Successfully encrypted f2fs filesystem on /dev/block/bootdevice/by-name/userdata
__mount(source=/dev/block/mapper/userdata,target=/data,type=f2fs)=0: Success
Installed fscrypt key ... to /data
wait_for_boot_completed done, triggering GC
```

A later boot loaded the existing metadata key and mounted `/data` successfully.
No encryption-disable option or cryptographic-check modification was needed.

For a separate, newly generated working disk, the first boot may still require
this stock Recovery initialization. Back up that working disk and all existing
sidecars before selecting Factory data reset; the menu erases its data. Do not
reset the already initialized working disk to launch it again.

## Other compatibility changes

The first native HVF run panicked at `IRG` (`0x9adf1108`). The local Hypervisor
feature query reports `ID_AA64PFR1_EL1.MTE=0` and six hardware breakpoints.

On hosts without MTE, the backend reserves breakpoint 5 for the EL1h
synchronous vector and handles register-only MTE arithmetic there, leaving
the reported host feature register unchanged. With allocation-tag access
unavailable, IRG and ADDG/SUBG produce a zero allocation tag, following
[Arm's IRG definition](https://support.arm.com/documentation/ddi0602/2022-09/Base-Instructions/IRG--Insert-Random-Tag-)
and [ADDG definition](https://support.arm.com/documentation/ddi0602/2022-12/Base-Instructions/ADDG--Add-with-Tag-).
Ordinary synchronous exceptions continue into the guest handler.

This path does not implement allocation-tag storage, tag checking, or EL0 MTE.
It observes VBAR at VM exits; this kernel exits to the UART after initializing
VBAR and before the first unsupported MTE instruction. The exception-vector
prologue must begin with `SUB SP, SP, #imm` or an unconditional branch.

The firmware's fstab mounts `sec_efs` at `/efs`, while the previous overlay
default was `efs`. The builder now records that partition in `boot.json`, and
the launcher passes the selection through `DM2Q_EFS_PARTITION`. Older inputs
retain their `efs` default.

`DM2Q_TRACE_GUEST_LOG=1` optionally observes selected native liblog writes from
the host, including vold and Android activity diagnostics. It reads guest
memory without changing guest memory or registers. Tracing is off by default.

## USB and ADB

The original panic at `drivers/usb/dwc3/dwc3-msm-core.c:7575` is the driver's
low-power watchdog (`msm_dwc3_dbg_check_task`). The log shows the peripheral
being stopped, followed by a new connection while the driver waits for LPM.
The supplied `lib/modules/dwc3-msm.ko` retains symbols and a bug table, which
identify that watchdog directly.

The controller model previously connected whenever a host cable and
`DCTL.RUN_STOP` were present. It ignored the board's VBUS-valid register, so
it could reconnect after the board had withdrawn VBUS to stop the peripheral.
The model now gates connections on `QSCRATCH_HS_PHY_CTRL.UTMI_OTG_VBUS_VALID`,
posts a disconnect when that signal is withdrawn, and reports an enabled
controller with no link as idle. The board driver's VBUS handling is visible
in [dwc3_override_vbus_status](https://github.com/samsung-sm8550/android_kernel_samsung_sm8550/blob/lineage-22.2/drivers/usb/dwc3/dwc3-msm-core.c).

The guest-MMIO regression test reproduces an attached host with absent VBUS,
VBUS withdrawal during an active connection, a controller reset/restart
without VBUS, and VBUS restoration. It fails on the old implementation and
passes after the fix. This tests the controller sequence independently of
the timing of Android's USB configuration changes.

The original watchdog is timing-dependent: a 75-second rerun of the old
stock-disk clone did not reproduce the panic. The regression above directly
reproduces the incorrect controller behavior instead of relying on that race.

The launcher again defaults `DM2Q_USB_CABLE_ATTACHED=1`. Set it to `0` to start
detached, or use `tools/dm2q-ctl.py --connect-usb` and `--disconnect-usb`.
`DM2Q_TRACE_USB=1` optionally traces controller register changes.

On the current working disk, Developer options and USB debugging are enabled
through Settings. Auto Blocker was turned off because it blocks USB debugging.
The Mac was authorized through the normal RSA fingerprint confirmation UI,
including "Always allow from this computer". Guest ADB authentication remains
enabled. The emulator registers as `emulator-5554` on this Mac:

```sh
adb devices -l
adb -s emulator-5554 shell
```

Use the emulator's explicit serial when other devices are attached. The TCP
bridge is on loopback port 5555; if using `adb connect 127.0.0.1:5555` as a
fallback, disconnect that transport before returning to the automatic
`emulator-5554` connection.

Verification with the fixed build completed an authenticated cold start,
three unplug/replug cycles, `adb reconnect`, manual screen sleep/wake, and
a 1,048,602-byte push/pull with identical contents. The guest boot ID remained
unchanged throughout those runtime checks. `ro.adb.secure` returns `1`,
`sys.boot_completed` returns `1`, and `sys.usb.state` is `sec_charging,adb`.

## Wi-Fi internet access

The initial inspection found Wi-Fi enabled and `EmulatorWiFi` visible in scan
results, with no saved networks and no address on `wlan0`. Connecting to the
existing virtual access point fixed that configuration gap:

```sh
adb -s emulator-5554 shell cmd wifi connect-network EmulatorWiFi open
adb -s emulator-5554 shell cmd wifi status
```

The same network is available in Settings → Connections → Wi-Fi. The profile
is stored in the working disk. DHCP supplies `10.0.2.15/24`, gateway
`10.0.2.2`, and virtual DNS server `10.0.2.3`; the existing networking backend
forwards traffic through the Mac's network. No Wi-Fi driver or packet-handling
code changes were needed for this firmware.

Verification includes gateway ping and DNS resolution, a successful HTTPS GET
of `https://www.baidu.com/` (HTTP 200), and the HTTPS connectivity probe at
`https://connectivitycheck.gstatic.com/generate_204` (HTTP 204). Both curl
requests used normal certificate verification and returned
`ssl_verify_result=0`. Android reports the Wi-Fi network as `VALIDATED`, and
Chrome renders the Baidu page with its Wi-Fi status icon visible.

Turning Wi-Fi off and on reconnected the saved network automatically and
passed the HTTPS connectivity check again. A cold start also reconnected
automatically and passed both HTTPS requests and Android network validation.
The first command-line observer was blocked by a renewed ADB authorization
prompt; final checks completed after accepting the normal system prompt.
Artifacts are recorded under `run-macos/S916BXXSAGZK4/wifi-debug/`.

## Remaining limitations

First-time setup used English (United Kingdom), the United Kingdom region,
and offline setup. Accounts and a screen-lock credential were skipped through
the standard setup UI; optional diagnostics, location scanning and
personalization were deselected. Auto Blocker was initially enabled, then
disabled through Settings for the ADB verification above. "Stay awake" while
charging is enabled in Developer options.

This verifies Android storage initialization, the One UI launcher, USB ADB and
internet access through the built-in Wi-Fi network, not
complete phone hardware support. Logs still report unsupported optional
camera, NFC, radio and vendor-service operations. Initial shader compilation
can delay screen updates. A black screen after inactivity can be normal
screen sleep; use the power button to wake the device.

## Validation and local evidence

All 16 tests pass:

```sh
python3 -m unittest discover -s tools/tests -v
```

The HVF tests require Apple silicon, a built emulator and `llvm-objcopy`.
They run synthetic guest code, including register-only MTE instructions,
ordinary UDF forwarding, and actual normal-to-Recovery warm resets. Recovery
tests check both inherited and existing bootconfig bytes in guest RAM.

Evidence under `run-macos/S916BXXSAGZK4/`:

- `firmware-build.log`: archive verification and boot-input generation.
- `recovery-bootconfig.log`: Recovery reset, encryption initialization and
  first successful `/data` mount.
- `factory-reset-confirmation.png`, `after-factory-init.png`: stock Recovery
  initialization on the emulator working disk.
- `normal-reboot-ui.log`: repeated encrypted mounts, setup activities and
  the first LauncherActivity display; also includes the USB panic.
- `setup-usb-off.png`, `setup-ready.png`: stock welcome and setup-complete UI.
- `one-ui-home.png`, `apps-current.png`: actual One UI home screenshots.
- `final-desktop-run.log`: cold start using the updated launcher with USB
  detached, encrypted `/data` mount, launcher and Settings activity startup.
- `coldboot-awake.png`, `settings-smoke-ready.png`: post-restart UI smoke checks.
- `one-ui-desktop-final.png`: desktop after the final cold start and Settings check.
- `usb-debug/regression-tests.log`: 16 passing tests, including USB VBUS gating.
- `usb-debug/vbus-before-fix-test.log`: the new USB regression failing on the old implementation.
- `usb-debug/adb-first-success.txt`: authenticated USB ADB shell, model and boot properties.
- `usb-debug/fixed-adb-run.log`: normal startup with USB attached after the controller fix.
- `usb-debug/adb-verification.json`, `usb-debug/adb-integration.log`: cold boot,
  file transfer, three USB reconnect cycles, ADB reconnect and screen sleep/wake checks.
- `usb-debug/adb-final-status.txt`: final authenticated shell and boot properties.
- `usb-debug/adb-desktop.png`: screenshot captured through USB ADB.
- `usb-debug/vbus-fix-build.log`: successful final CMake/Ninja build.
- `wifi-debug/wifi-before.txt`: initial Wi-Fi state with no saved networks.
- `wifi-debug/wifi-connected.txt`, `wifi-debug/connectivity-connected.txt`:
  connection, DHCP address, DNS, routes and Android's validated network state.
- `wifi-debug/https-probes.txt`, `wifi-debug/network-probes.txt`: HTTPS, DNS
  and gateway checks.
- `wifi-debug/browser-initial.png`: Chrome rendering an HTTPS web page.
- `wifi-debug/wifi-toggle.log`: automatic reconnect and HTTPS after toggling Wi-Fi.
- `wifi-debug/final-verification.log`, `wifi-debug/verification.json`:
  network persistence and HTTPS checks after restarting the emulator.
- `wifi-debug/browser-after-coldboot.png`: Chrome page loading after the restart.
- `wifi-debug/coldboot-verification.log`: initial observer blocked by ADB
  authorization before final verification.
- `wifi-debug/final-wifi-run.log`: launch using the default launcher settings.

The generated Image, ramdisk, device tree and command-line file also passed
the `SHA256SUMS` verification recorded when the firmware inputs were built.
