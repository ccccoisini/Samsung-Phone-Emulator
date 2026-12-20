# SM-F7210 firmware diagnostic

The emulator builds successfully on the local Apple silicon Mac with
`sh tools/macos/build.sh`. The resulting `build-macos/dm2q-emu` passes
`codesign --verify` and includes the Hypervisor and JIT entitlements.
This verifies the build, not the README's claims about booting Android.

The supplied package is
`samsungROM/SAMFW.COM_SM-F7210_BRI_F7210ZSS8HYI1_fac.zip`.
Its actual vendor boot device trees identify:

| Model | Compatible | Qualcomm msm-id |
| --- | --- | --- |
| Qualcomm Technologies, Inc. Cape SoC | `qcom,cape` | `0x212 0x10000` |
| Qualcomm Technologies, Inc. Waipio v2 SoC | `qcom,waipio` | `0x1c9 0x20000` |

The device tree overlays identify `Samsung B4Q PROJECT`. In contrast, the
firmware builder selects Kalama v2 (`0x207 0x20000`), and the emulator's
register map and peripheral implementations target SM8550 / dm2q.

The package has a version 4 `boot.img` with a 1,980,758-byte ramdisk and no
`init_boot.img` in its AP archive. The current builder unconditionally reads
`init_boot.img`. Supporting this older boot layout would only fix extraction;
it would not implement the missing platform.

For diagnosis, the original kernel was extracted, the Cape device tree was
merged with the supplied B4Q overlay for board revision 13, and the vendor
and boot ramdisks were combined. These generated inputs are under
`run-macos/firmware-probe/f7210/`; the supplied ZIP was not changed.
No complete UFS disk was built or attached, so these were early kernel
diagnostics, not full ROM boot tests.

Two headless HVF runs were made with one guest core:

- With `--samsung-rkp --arm32`, execution stopped at `0xffffffc008016138`
  with `too many kernel return sites for ARM32 breakpoints`. The existing
  ARM32 return interception accepts only two matching kernel return sites.
  Log: `run-macos/firmware-probe/f7210/boot-attempt.log`.
- With `--samsung-rkp` and no ARM32 interpreter, the 15-second run repeatedly
  called KDP function `0xc300c002`, command `0x10`, receiving
  `0xffffffffffffffea`. There were 14,567,173 calls for that command and zero
  UART output bytes. The time limit ended the process with status `Ok`;
  this does not mean Android booted.
  Log: `run-macos/firmware-probe/f7210/boot-arm64-only.log`.

Re-run the first diagnostic using the generated local inputs:

```sh
build-macos/dm2q-emu --backend hvf --display headless \
  --samsung-rkp --arm32 --cores 1 --run-seconds 15 \
  --kernel run-macos/firmware-probe/f7210/Image \
  --dtb run-macos/firmware-probe/f7210/dtb-cape.dtb \
  --initrd run-macos/firmware-probe/f7210/ramdisk.cpio \
  --append "$(cat run-macos/firmware-probe/f7210/cmdline)"
```

Omit `--arm32` to reproduce the second diagnostic. Both commands exercise
the existing dm2q hardware model with foreign boot inputs.

Reproduce platform inspection without allocating a disk:

```sh
python3 tools/build-firmware.py \
  samsungROM/SAMFW.COM_SM-F7210_BRI_F7210ZSS8HYI1_fac.zip --inspect
```

`--inspect` reports metadata and returns success when inspection succeeds,
including for an unsupported SoC; check `soc_compatible` in the JSON.
A normal firmware build rejects this package before extracting the archives
or creating an output directory or disk.

The platform inspection and early rejection checks have nine regression
tests, run with `python3 -m unittest discover -s tools/tests -v`. The supplied
LZ4-compressed package was also checked through both `--inspect` and the
normal build entry point; the latter exited with code 1 without creating
the requested output or work directories. Build output is preserved in
`run-macos/build.log`.

Running this ROM requires an actual Cape/B4Q platform port, including the
boot layout, kernel interfaces, register map, interrupts, clocks, storage,
display and other peripherals. The diagnostic inputs do not provide that
support, and Android has not reached the setup wizard or home screen.
