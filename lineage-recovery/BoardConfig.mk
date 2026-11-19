# SPDX-License-Identifier: Apache-2.0
# Lineage Recovery trial with exact preserved stock kernel/DTB and v2 geometry.
TARGET_ARCH := arm64
TARGET_ARCH_VARIANT := armv8-a
TARGET_CPU_VARIANT := generic
TARGET_CPU_ABI := arm64-v8a
TARGET_2ND_ARCH := arm
TARGET_2ND_ARCH_VARIANT := armv8-a
TARGET_2ND_CPU_VARIANT := generic
TARGET_2ND_CPU_ABI := armeabi-v7a
TARGET_2ND_CPU_ABI2 := armeabi
TARGET_BOARD_PLATFORM := mt6768
TARGET_BOOTLOADER_BOARD_NAME := t402aa
TARGET_NO_BOOTLOADER := true
TARGET_NO_KERNEL := false
TARGET_NO_RECOVERY := false
TARGET_PREBUILT_KERNEL := .onn-stock-recovery/kernel

BOARD_BOOT_HEADER_VERSION := 2
BOARD_KERNEL_BASE := 0x40000000
BOARD_KERNEL_PAGESIZE := 2048
BOARD_MKBOOTIMG_ARGS := --header_version 2 --kernel_offset 0x00080000 \
    --ramdisk_offset 0x07c80000 --tags_offset 0x0bc80000 --dtb_offset 0x0bc80000
# Existing reviewed RECOVERY-only init guard recognizes this legacy trial marker.
# It forces recovery even for normal boot; never install as a permanent boot image.
BOARD_KERNEL_CMDLINE := bootopt=64S3,32N2,64N2 androidboot.journey.customer=1 androidboot.init_fatal_panic=true twrpfastboot=1
BOARD_BOOTIMAGE_PARTITION_SIZE := 33554432
BOARD_USES_RECOVERY_AS_BOOT := true
BOARD_INCLUDE_DTB_IN_BOOTIMG := true
BOARD_PREBUILT_DTBIMAGE_DIR := .onn-stock-recovery
BOARD_RAMDISK_USE_LZ4 := false
BOARD_AVB_ENABLE := true
BOARD_AVB_BOOT_KEY_PATH := external/avb/test/data/testkey_rsa2048.pem
BOARD_AVB_BOOT_ALGORITHM := SHA256_RSA2048
BOARD_AVB_BOOT_ROLLBACK_INDEX := 0
BOARD_AVB_BOOT_ROLLBACK_INDEX_LOCATION := 3

TARGET_USERIMAGES_USE_EXT4 := true
BOARD_USES_METADATA_PARTITION := true
BOARD_FLASH_BLOCK_SIZE := 131072
BOARD_SUPER_PARTITION_SIZE := 6777995264
TARGET_COPY_OUT_VENDOR := vendor
TARGET_COPY_OUT_PRODUCT := product
TARGET_COPY_OUT_SYSTEM_EXT := system_ext
BOARD_PRODUCTIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_SYSTEM_EXTIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := ext4
TARGET_RECOVERY_FSTAB := device/onn/100135925/lineage-recovery/recovery.fstab
TARGET_RECOVERY_DEVICE_DIRS := device/onn/100135925/lineage-recovery
TARGET_RECOVERY_UI_LIB := librecovery_ui_default
# Preserve the first user-verified display format. Minui names describe pixel
# packing; framebuffer channel-offset reports alone do not determine this value.
TARGET_RECOVERY_PIXEL_FORMAT := BGRA_8888
TARGET_SCREEN_DENSITY := 160
# Use upstream's pre-rendered mdpi resources at the captured stock density.
TARGET_USES_LOGD := true
WITH_DEXPREOPT := false

# Only these recovery products build this policy; native LOS retains its
# accepted system/vendor policy and the original kernel/vendor stack.
BOARD_VENDOR_SEPOLICY_DIRS += device/onn/100135925/lineage-recovery/sepolicy

include vendor/lineage/config/BoardConfigSoong.mk
