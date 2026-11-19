# SPDX-License-Identifier: Apache-2.0
include build/make/target/board/gsi_arm64/BoardConfig.mk

BOARD_ROOT_EXTRA_SYMLINKS := $(filter-out /vendor/firmware_mnt:/firmware /mnt/vendor/persist:/persist,$(BOARD_ROOT_EXTRA_SYMLINKS))
TARGET_BOARD_PLATFORM := mt6768
TARGET_BOOTLOADER_BOARD_NAME := t402aa
TARGET_NO_KERNEL := true
TARGET_NO_RECOVERY := true
TARGET_SYSTEM_PROP += device/onn/100135925/system.prop
