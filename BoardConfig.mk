# SPDX-License-Identifier: Apache-2.0
ifeq ($(TARGET_PRODUCT),twrp_100135925)
include device/onn/100135925/recovery/BoardConfig.mk
else ifeq ($(TARGET_PRODUCT),lineage_recovery_trial_100135925)
include device/onn/100135925/lineage-recovery/BoardConfig.mk
else ifeq ($(TARGET_PRODUCT),lineage_recovery_100135925)
include device/onn/100135925/lineage-recovery/combined/BoardConfig.mk
else ifneq (,$(filter lineage_100135925_a16 lineage_100135925_a17,$(TARGET_PRODUCT)))
include device/onn/100135925/android16/BoardConfig.mk
ifeq ($(TARGET_PRODUCT),lineage_100135925_a17)
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += device/onn/100135925/sepolicy/stock
endif
else
# First framework experiment: reuse upstream ARM64 GSI architecture defaults.
# This does not construct or replace boot, DTBO, recovery, or vendor images.
include build/make/target/board/generic_arm64/BoardConfig.mk

# Generic QCOM aliases carry vendor-only labels absent from retained policy.
# Stock uses /vendor/firmware and /mnt/vendor/persist directly, without aliases.
BOARD_ROOT_EXTRA_SYMLINKS := $(filter-out /vendor/firmware_mnt:/firmware /mnt/vendor/persist:/persist,$(BOARD_ROOT_EXTRA_SYMLINKS))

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
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += \
    device/onn/100135925/sepolicy/private \
    device/onn/100135925/sepolicy/stock
endif
