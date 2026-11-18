# SPDX-License-Identifier: Apache-2.0
# Recovery-only bring-up. No replacement system/vendor image or OTA.
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_minimal.mk)

PRODUCT_NAME := twrp_100135925
PRODUCT_DEVICE := 100135925
PRODUCT_BRAND := onn
PRODUCT_MANUFACTURER := onn
PRODUCT_MODEL := 100135925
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
PRODUCT_COPY_FILES += \
    .onn-stock-recovery/adb_keys:root/adb_keys

# Supported, exact allowlist for the three reviewed upstream TWRP Soong plugins.
BUILD_BROKEN_PLUGIN_VALIDATION := \
    soong-libaosprecovery_defaults \
    soong-libminuitwrp_defaults \
    soong-libguitwrp_defaults
