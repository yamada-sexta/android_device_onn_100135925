# SPDX-License-Identifier: Apache-2.0
$(call inherit-product, device/generic/common/gsi_arm64.mk)
$(call inherit-product, vendor/lineage/config/common_full_tablet_wifionly.mk)

PRODUCT_NAME := lineage_100135925_a16
PRODUCT_DEVICE := 100135925
PRODUCT_BRAND := onn
PRODUCT_MANUFACTURER := onn
PRODUCT_MODEL := 100135925
PRODUCT_CHARACTERISTICS := tablet

# Build the device's installed package set into the merged ext4 system image.
USE_SOONG_DEFINED_SYSTEM_IMAGE := false
PRODUCT_SOONG_DEFINED_SYSTEM_IMAGE :=
PRODUCT_ENFORCE_ARTIFACT_PATH_REQUIREMENTS :=
PRODUCT_USE_DYNAMIC_PARTITION_SIZE := true
PRODUCT_EXTRA_VNDK_VERSIONS := 31
# Keep the normal platform policy for this installed system.
PRODUCT_INSTALL_DEBUG_POLICY_TO_SYSTEM_EXT :=

PRODUCT_SYSTEM_PROPERTIES += \
    ro.sf.lcd_density=160 \
    bluetooth.profile.a2dp.source.enabled=true \
    bluetooth.profile.avrcp.target.enabled=true \
    bluetooth.profile.bas.client.enabled=true \
    bluetooth.profile.hfp.ag.enabled=true \
    bluetooth.profile.hid.device.enabled=true \
    bluetooth.profile.hid.host.enabled=true \
    bluetooth.profile.map.server.enabled=true \
    bluetooth.profile.opp.enabled=true \
    bluetooth.profile.pan.nap.enabled=true \
    bluetooth.profile.pan.panu.enabled=true
PRODUCT_PRODUCT_PROPERTIES += ro.adb.secure=1

PRODUCT_PACKAGE_OVERLAYS := device/onn/100135925/overlay $(PRODUCT_PACKAGE_OVERLAYS)
PRODUCT_COPY_FILES += \
    device/onn/100135925/init/init.onn.charger.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.onn.charger.rc \
    device/onn/100135925/init/init.onn.wifi-country.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.onn.wifi-country.rc
DEVICE_FRAMEWORK_COMPATIBILITY_MATRIX_FILE += device/onn/100135925/compatibility_matrix.xml

# Build system only. The initial port uses the existing boot and vendor stack.
TARGET_NO_KERNEL_OVERRIDE := true
TARGET_SKIP_OTA_PACKAGE := true
PRODUCT_BUILD_GENERIC_OTA_PACKAGE := false
PRODUCT_BUILD_SYSTEM_IMAGE := true
PRODUCT_BUILD_BOOT_IMAGE := false
PRODUCT_BUILD_RECOVERY_IMAGE := false
PRODUCT_BUILD_VENDOR_BOOT_IMAGE := false
PRODUCT_BUILD_INIT_BOOT_IMAGE := false
PRODUCT_BUILD_PVMFW_IMAGE := false
PRODUCT_BUILD_VENDOR_IMAGE := false
PRODUCT_BUILD_VBMETA_IMAGE := false
PRODUCT_BUILD_SUPER_PARTITION := false
PRODUCT_BUILD_SUPER_EMPTY_IMAGE := false
