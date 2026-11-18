# SPDX-License-Identifier: Apache-2.0
# Stock MT8786 boot-v2 recovery-as-boot, separate from the LOS GSI board.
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
BOARD_KERNEL_CMDLINE := bootopt=64S3,32N2,64N2 androidboot.journey.customer=1 androidboot.init_fatal_panic=true twrpfastboot=1
BOARD_BOOTIMAGE_PARTITION_SIZE := 33554432
BOARD_USES_RECOVERY_AS_BOOT := true
BOARD_INCLUDE_DTB_IN_BOOTIMG := true
BOARD_PREBUILT_DTBIMAGE_DIR := .onn-stock-recovery
BOARD_RAMDISK_USE_LZ4 := false
# Normal LK loading follows stock vbmeta's chained boot descriptor. An unlocked
# device can tolerate an untrusted development key, but not absent metadata.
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
TARGET_RECOVERY_FSTAB := device/onn/100135925/recovery/recovery.fstab
TARGET_RECOVERY_DEVICE_DIRS := device/onn/100135925

TW_THEME := portrait_mdpi
TARGET_SCREEN_WIDTH := 800
TARGET_SCREEN_HEIGHT := 1280
TARGET_RECOVERY_PIXEL_FORMAT := BGRA_8888
TW_EXCLUDE_DEFAULT_USB_INIT := true
# Initial profile exposes ADB only; MTP needs its own storage/gadget acceptance.
TW_EXCLUDE_MTP := true
TW_EXCLUDE_TWRPAPP := true
TW_EXCLUDE_NANO := true
TW_EXCLUDE_BASH := true
TW_INCLUDE_NTFS_3G := true
TW_NO_FLASH_CURRENT_TWRP := true
TW_HAS_NO_RECOVERY_PARTITION := true
TW_SKIP_ADDITIONAL_FSTAB := true
TW_DEVICE_VERSION := onn-bringup-1
TWRP_INCLUDE_LOGCAT := true
TARGET_USES_LOGD := true
# Recovery contains no framework/apps to dex-preopt.
WITH_DEXPREOPT := false

# First runtime image deliberately excludes userdata and its automatic settings/
# script/decryption path. FBE and writable storage need a subsequent bound trial.
TW_INCLUDE_CRYPTO :=
include vendor/twrp/config/BoardConfigTWRP.mk
include vendor/lineage/config/BoardConfigSoong.mk
