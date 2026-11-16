# SPDX-License-Identifier: Apache-2.0
# First framework experiment: reuse upstream ARM64 GSI architecture defaults.
# This does not construct or replace boot, DTBO, recovery, or vendor images.
include build/make/target/board/generic_arm64/BoardConfig.mk

TARGET_BOARD_PLATFORM := mt6768
TARGET_BOOTLOADER_BOARD_NAME := t402aa
TARGET_NO_KERNEL := true
TARGET_NO_RECOVERY := true
