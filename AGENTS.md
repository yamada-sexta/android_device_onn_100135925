# Working Instructions — `android_device_onn_100135925`

- **Per-device development log (`PROGRESS.md`):** On the build server, read and update the out-of-tree log at `/mnt/usb3/lineageos/devices/onn_100135925/PROGRESS.md` (and read `/mnt/usb3/lineageos/devices/onn_100135925/AGENTS.md` for full host paths). When working in a standalone checkout, keep any local `PROGRESS.md` ignored and out of git.
- **Per-device benchmarks & captures:** Keep all benchmarks, profiling logs, screenshots, stock backups, and flashing images out of git (under `/mnt/usb3/lineageos/devices/onn_100135925/{benchmarks,backups,artifacts}` on the build host).
- **Publishable repository scope:** This repository contains publishable device configuration (`BoardConfig.mk`, `lineage_100135925*.mk`, `android16/`, `android17/`, `init/`, `overlay/`, `sepolicy/`, `vintf_legacy/`, `recovery/`, `lineage-recovery/`), Android platform patches (`patches/`), and Linux 4.19 & 6.12 kernel/graphics patches (`kernel/`).
- **Never commit** `PROGRESS.md`, benchmarks, raw captures, credentials, device serial numbers, chip IDs, EMMC CIDs, userdata, stock ROM dumps, signing keys, ADB keys, or calibration files.
- **Review staged content and file sizes** (`git diff --cached --stat`) before every commit or push.
- **Device safety during hardware testing:**
  - Verify the target device and pass an explicit ADB/fastboot serial; keep one USB operator at a time.
  - Keep tablet audio streams muted (`0`) before UI/benchmark/video testing.
  - Do not run `adb reboot recovery` directly on Linux `6.12.58` (`boot-recovery` loops on 6.12 recovery); use `adb reboot bootloader` (LK fastboot) or flash the `4.19.325` boot image first when recovery is needed.
