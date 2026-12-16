# onn 100135925 (`t402aa`) Linux 4.19.325 LTS Kernel Port

Reproducible kernel port upgrading the onn 100135925 (`mt8786` / `mt6768`) from the stock prebuilt `4.19.191-gc03d58ae21f3` kernel to `4.19.325-cip136-st20`.

## Pinned Upstream Base

See [`upstream-kernel-revision.txt`](upstream-kernel-revision.txt):

- Repository: `https://github.com/LineageOS/android_kernel_xiaomi_mt6768.git`
- Branch: `lineage-24.0`
- Commit: `6fbdf4e6800ab732f8f132cd3eca05b26e357255`
- Compiler: LineageOS prebuilt Clang `r510928` (`LLVM=1 LLVM_IAS=1`)

## Contents

- `patches/0001-t402aa-mt6768-4.19.325-board-fixes.patch`:
  - Wires `t402aa` board drivers into Kconfig/Makefile/lists (Jadard touch, AW3641E flash, SC520CS/SC202CS cameras, 3x `t402aa` LCM panels, AW35616 Type-C TCPC, UPM6910D charger).
  - Guards Xiaomi-only `:bklic=` command-line parsing in `mtk_leds.c` and `mtkfb.c` (prevents early `NULL + 0x7` panic on stock `t402aa` cmdline).
  - Restores stock `t402aa` 8-bit `LED_FULL = 255` and 10-bit `1023` BLS PWM period (`include/linux/leds.h`, `mtk_leds_sw.h`, `mtk_leds_drv.c`, `mtk_leds.c`, `ddp_pwm.c`), reverting Xiaomi's 11-bit (`2047`) backlight scaling.
  - Adds stock `t402aa` dual 1-wire pulse-controlled external speaker amps (`extamp` GPIO17 + `extamp02` GPIO19) in `mt6768-afe-common.h`, `mt6768-afe-control.c`, `mt6768-afe-gpio.c`, and `mt6768-mt6358.c`.
  - Switches `MAIN` and `SUB` camera `DVDD` power rails from GPIO to `IMGSENSOR_HW_ID_REGULATOR` (`vcamd`) in `imgsensor_cfg_table.c`.
  - Adds OpenSSL 3 host-tool compatibility in `scripts/extract-cert.c` and reproducible `scripts/mkcompile_h`.
- `overlay/`:
  - `arch/arm64/configs/vendor/t402aa.config` (0 mismatches against Android `android-base.config` and `non_debuggable.config`; enables stock GenieZone, USB PD, built-in `wmt_drv` / `wlan_drv_gen4m` / `bt_drv_connac1x` / `gps_drv`).
  - `drivers/input/touchscreen/jadard/` (`JD9366T` TDDI touch with stock 180° coordinate inversion and exported `jd9366t_set_reset_pin_value_for_lcd()`).
  - `drivers/misc/mediatek/lcm/{jd9366tc_hd_dsi_vdo_jt_int_t402aa,jd9366tc_hd_dsi_vdo_jadard_innolux_t402aa,ili9881t_hd_dsi_vdo_ilitek_boe_t402aa}/` (in-cell TDDI sleep/wake power sequencing matched to stock `t402aa`).
  - `drivers/misc/mediatek/imgsensor/src/common/v1/{sc520cs_mipi_raw,sc202cs_mipi_raw,sc202cs_mipi_sub_raw}/` (rear `SC520CS` `0x3221=0x66` `IMAGE_HV_MIRROR`, front `SC202CS_SUB` `0x3221=0x00` `IMAGE_NORMAL`).
  - `drivers/misc/mediatek/flashlight/flashlights-aw3641.c` (AW3641E direct GPIO flash/torch).
  - `drivers/power/supply/mediatek/charger/upm6910.{c,h}` (UPM6910D charger accepting stock `part_no = 0x7`).
  - `drivers/misc/mediatek/typec/tcpc/tcpc_aw35616.{c,h}` (AW35616 Type-C PD controller).

## Build

Using the companion bring-up scripts repository (or applying `patches/` + `overlay/` directly onto the pinned upstream checkout):

```bash
# Apply patch + board overlay onto a clean checkout and build Image.gz
<bringup-repo>/scripts/build-kernel-4.19.325.sh --apply --configure

# Incremental rebuild + package AVB-signed boot-4.19.325.img
<bringup-repo>/scripts/build-kernel-4.19.325.sh --package
```

## Linux 6.12 Bring-Up (`experiments/6.12/`)

Experimental Linux `6.12.58` patches, board drivers (`mt6768-cpufreq.c`, `mt6768-thermal.c`, `mt6768-dvfsrc-opp-fix.patch`), DRM/minigbm/drmhwc fixes, ThinLTO config (`t402aa-6.12-thinlto.config`), and the Mali-G52 `r49p1` platform integration (`mali-r49p1-mt6768-t402aa/`) live under `kernel/experiments/6.12/`.

To upgrade 64-bit userspace from stock Mali `r32p1` (Vulkan 1.1.177) to a matched MT6768 Mali `r49p1` `libGLES_mali.so` (OpenGL ES 3.2 + conformant Vulkan 1.3.278) without modifying factory `vendor_a`, `system_a`, or `vbmeta_a`, stage the 64-bit `r49p1` userspace EROFS image in the unused `vendor_boot_a` partition (alongside `android.hardware.vulkan.version-1_3.xml` as `/etc/permissions/android.hardware.vulkan.version.xml`), mount it read-only onto `/vendor_dlkm` (`wait,slotselect,first_stage_mount,nofail`) ahead of `/mnt/t402aa-vendor-graphics:/vendor` in `t402aa-graphics-init.rc`, append `t402aa-mali-r49p1-vendor.prop` to the overlaid `/vendor/build.prop`, and build `t402aa-gpu-aux-shim.c` (`GpuAuxBlitAHardwareBuffer`) and `t402aa-gralloc-extra-shim.c` (default YUV `sf_info.status` colorspace bits for MediaTek `r49p1` camera/video CSC). Loading signed `zsmalloc.ko` + `zram.ko` with `swapon_all /vendor/etc/fstab.enableswap` enables ~1.6 GiB ZRAM swap for 3 GiB RAM multitasking.
