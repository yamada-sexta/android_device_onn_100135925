# SPDX-License-Identifier: Apache-2.0
# Recovery-only trial. The forced recovery ramdisk is not a permanent boot image.
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_minimal.mk)

PRODUCT_NAME := lineage_recovery_trial_100135925
PRODUCT_DEVICE := 100135925
PRODUCT_BRAND := onn
PRODUCT_MANUFACTURER := onn
PRODUCT_MODEL := 100135925
PRODUCT_CHARACTERISTICS := tablet
PRODUCT_SHIPPING_API_LEVEL := 34
PRODUCT_USE_DYNAMIC_PARTITIONS := true
AB_OTA_UPDATER := true
AB_OTA_PARTITIONS := boot dtbo system system_ext product vendor
PRODUCT_ENFORCE_VINTF_MANIFEST := false

PRODUCT_BUILD_SYSTEM_IMAGE := false
PRODUCT_BUILD_SYSTEM_EXT_IMAGE := false
PRODUCT_BUILD_PRODUCT_IMAGE := false
PRODUCT_BUILD_VENDOR_IMAGE := false
PRODUCT_BUILD_VENDOR_BOOT_IMAGE := false
PRODUCT_BUILD_INIT_BOOT_IMAGE := false
PRODUCT_BUILD_ODM_IMAGE := false
PRODUCT_BUILD_USERDATA_IMAGE := false
PRODUCT_BUILD_CACHE_IMAGE := false
PRODUCT_BUILD_VBMETA_IMAGE := false
PRODUCT_BUILD_SUPER_PARTITION := false
PRODUCT_BUILD_SUPER_EMPTY_IMAGE := false
PRODUCT_BUILD_RECOVERY_IMAGE := true
TARGET_SKIP_OTA_PACKAGE := true
TARGET_FORCE_OTA_PACKAGE := false

PRODUCT_SYSTEM_PROPERTIES += ro.adb.secure=1 ro.adb.secure.recovery=1
PRODUCT_COPY_FILES += .onn-stock-recovery/adb_keys:root/adb_keys

# Supply the same upstream version values as a full Lineage product without
# inheriting its unrelated apps/services into this minimal recovery product.
# LINEAGE_BUILD also selects common product policy, including permissive
# userdebug recovery. Scope it to version evaluation, then restore its input.
# The build system emits the resulting version properties itself.
onn_recovery_saved_lineage_build := $(LINEAGE_BUILD)
LINEAGE_BUILD := $(PRODUCT_DEVICE)
include vendor/lineage/config/version.mk
LINEAGE_BUILD := $(onn_recovery_saved_lineage_build)
