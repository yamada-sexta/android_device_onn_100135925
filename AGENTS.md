# Working Instructions — `android_device_onn_100135925`

- **Per-device development log (`PROGRESS.md`):** Keep `PROGRESS.md` out-of-tree in the per-device host directory (and ignored by git in any standalone checkout).
- **Per-device benchmarks & captures:** Keep all benchmarks, profiling logs, screenshots, stock backups, and flashing images out of git in the per-device host directory (`benchmarks/`, `backups/`, `artifacts/`).
- **Publishable repository scope:** This repository contains publishable device configuration (`BoardConfig.mk`, `lineage_100135925*.mk`, `android16/`, `android17/`, `init/`, `overlay/`, `sepolicy/`, `vintf_legacy/`, `recovery/`, `lineage-recovery/`), Android platform patches (`patches/`), and Linux 4.19 & 6.12 kernel/graphics patches (`kernel/`).
- **Never commit** `PROGRESS.md`, benchmarks, raw captures, credentials, device serial numbers, chip IDs, EMMC CIDs, userdata, stock ROM dumps, signing keys, ADB keys, or calibration files.
- **Review staged content and file sizes** (`git diff --cached --stat`) before every commit or push.
- **Device safety during hardware testing:**
  - Verify the target device and pass an explicit ADB/fastboot serial; keep one USB operator at a time.
  - Keep tablet audio streams muted (`0`) before UI/benchmark/video testing.
  - Do not run `adb reboot recovery` directly on Linux `6.12.58` (`boot-recovery` loops on 6.12 recovery); use `adb reboot bootloader` (LK fastboot) or flash the `4.19.325` boot image first when recovery is needed.
