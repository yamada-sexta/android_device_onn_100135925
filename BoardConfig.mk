# SPDX-License-Identifier: Apache-2.0
# First framework experiment: reuse upstream ARM64 GSI architecture defaults.
# This does not construct or replace boot, DTBO, recovery, or vendor images.
include build/make/target/board/generic_arm64/BoardConfig.mk

TARGET_BOARD_PLATFORM := mt6768
TARGET_BOOTLOADER_BOARD_NAME := t402aa
TARGET_NO_KERNEL := true
TARGET_NO_RECOVERY := true

# Retained vendor USB init reads the OEM marketing name before /data mounts.
TARGET_SYSTEM_PROP += device/onn/100135925/system.prop

# Stock vendor/policy is retained; emit Lineage's matching dynamic policy on
# system_ext instead of assuming a newly built vendor policy will be installed.
TARGET_USES_PREBUILT_VENDOR_SEPOLICY := true

# Permit the physical-userdata guard to distinguish normal boots from DSU.
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += device/onn/100135925/sepolicy/private
