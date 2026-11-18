# SPDX-License-Identifier: Apache-2.0
include device/onn/100135925/lineage-recovery/BoardConfig.mk

# Honor the loader's force_normal_boot selection. Do not apply the trial guard.
BOARD_KERNEL_CMDLINE := bootopt=64S3,32N2,64N2 androidboot.journey.customer=1 androidboot.init_fatal_panic=true
# Stock loader-facing header is 12.0.0/2025-03 despite the working A14 system.
# These supported arguments follow generated version flags; preserve the packed
# original header word while keeping the recovery framework properties at A14.
BOARD_MKBOOTIMG_ARGS += --os_version 12.0.0 --os_patch_level 2025-03-05
TARGET_RECOVERY_FSTAB := device/onn/100135925/lineage-recovery/combined/recovery.fstab

# Soong installs snapuserd_ramdisk and its snapuserd symlink directly into
# recovery/root/first_stage_ramdisk for BOARD_USES_RECOVERY_AS_BOOT. Keep that
# supported placement; do not copy a second module into the recovery namespace.
