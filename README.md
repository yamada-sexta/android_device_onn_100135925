# LineageOS Device Tree for onn. 10.1" Tablet (`100135925` / `t402aa`)

Standalone LineageOS device configuration, Android platform patches, and Linux `4.19.325` / `6.12.58` kernel & graphics bring-up patches for the **onn. 10.1" Wi-Fi Tablet (`100135925`, board `t402aa`, MediaTek MT8786 / MT6768)**.

## Hardware Summary

| Component | Details |
| --- | --- |
| SoC | MediaTek MT8786 / MT6768 (2× Cortex-A75 @ 2.0 GHz + 6× Cortex-A55 @ 1.8 GHz) |
| GPU | ARM Mali-G52 MC2 (Bifrost r1) |
| Display | 10.1" 1280×800 Jadard DSI command-mode panel (`jadard-jt-int`) |
| Connectivity | MediaTek MT6631 (Wi-Fi / Bluetooth / GPS / FM) |
| Power / Charger | MT6358 PMIC + UPM6910 charger |
| Partitions | A/B (`_a` / `_b`), dynamic `super`, retained stock `vendor` (VNDK 31) |

## Repository Structure

- **Device & product configuration (root, `android16/`, `android17/`, `init/`, `overlay/`, `sepolicy/`, `vintf_legacy/`, `release/`):**
  - `lineage_100135925_a17.mk` — LineageOS 24 / Android 17 retained-vendor Wi-Fi tablet target (primary active target).
  - `lineage_100135925_a16.mk` — LineageOS 23 / Android 16 target.
  - `lineage_100135925.mk` — LineageOS 21 / Android 14 retained-vendor target.
  - `lineage_recovery_100135925.mk` & `twrp_100135925.mk` — recovery configurations (`recovery/`, `lineage-recovery/`).
  - Retained-vendor architecture merges `product` and `system_ext` into `system`, preserves stock `vendor`, and ships no proprietary binaries or permissive SELinux policies.
- **Android platform patches (`patches/`):**
  - Framework, `init`, `fs_mgr`, and `vold` userdata-preservation patches (`android17-preserve-userdata-*.patch`).
  - Retained-vendor BPF/bpfloader compatibility (`android17-stock-bpf*.patch`) and VNDK 31 placement (`gsi-retained-vendor-vndk-placement.patch`).
  - Brightness debounce (`*display-global-brightness-debounce.patch`), rear camera EIS guard (`android17-camera-disable-rear-eis.patch`), Downloads stock-schema migration (`downloads-stock-schema.patch`), recovery fastboot slot success (`recovery-fastboot-slot-success.patch`), and selective build scoping (`android17-scope-*.patch`).
- **Kernel & graphics bring-up (`kernel/`):**
  - **Linux `4.19.325`:** `kernel/patches/0001-t402aa-mt6768-4.19.325-board-fixes.patch` (retained-stock-compatible kernel baseline; see `kernel/README.md`).
  - **Linux `6.12.58` native bring-up (`kernel/experiments/6.12/`):**
    - Board device trees and overlays (`mt8786-onn-t402aa*.dts*`).
    - Native `mediatek-drm` display, DSI command mode, OVL QoS/IRQ handoff, `disp-pwm` backlight, and Jadard panel driver (`panel-onn-t402aa-jadard-jt-int.c`).
    - Open-source **Panfrost + PanVK** (`Mesa` + `minigbm` + `drm_hwcomposer`) patches, including Android `cros_gralloc_handle` YUV EGL import (`mesa-panvk-enable-v7.patch`) and ramdisk packaging helpers (`stage-mesa-android-cross.py`, `stage-android-graphics.py`, `package-android-graphics-ramdisk.py`).
    - **CPU `cpufreq` + CCI DVFS** (`mt6768-cpufreq.c`, `mt6768-cpufreq-dvfs.patch`), **GPU Panfrost `devfreq`** (`mt6768-panfrost-devfreq.patch`), and **MT6768 AUXADC thermal controller + CPU/GPU passive/critical cooling** (`mt6768-thermal.c`).
    - Audio, camera/ISP/MDP/AW3641 flashlight, VCodec/VCU, Wi-Fi/BT/GPS/SCP, Trustonic TEE, MT6358/UPM6910 battery & charger, and scoped SELinux `.cil` modules.

## Out-of-Tree Policy

Per-device development logs (`PROGRESS.md`), benchmark suites and results (`benchmarks/`), stock ROM backups (`backups/`), flashing images, and raw device captures (`artifacts/`) are intentionally excluded via `.gitignore` and maintained per-device outside of this repository. See [`AGENTS.md`](AGENTS.md) for agent workflow and safety rules.
