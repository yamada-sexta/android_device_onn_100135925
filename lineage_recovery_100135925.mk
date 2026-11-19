# SPDX-License-Identifier: Apache-2.0
# Combined normal/recovery candidate; offline validation is not boot acceptance.
$(call inherit-product, device/onn/100135925/lineage_recovery_trial_100135925.mk)
PRODUCT_NAME := lineage_recovery_100135925

PRODUCT_PACKAGES += snapuserd_ramdisk android.hardware.boot-service.default_recovery fastbootd \
    update_engine_sideload
PRODUCT_COPY_FILES += \
    device/onn/100135925/lineage-recovery/combined/fstab.stock:root/first_stage_ramdisk/fstab.mt8786 \
    device/onn/100135925/lineage-recovery/combined/fstab.stock:root/first_stage_ramdisk/fstab.mt6768
