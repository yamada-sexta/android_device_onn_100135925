# SPDX-License-Identifier: Apache-2.0
# Retained-vendor Wi-Fi tablet, with product/system_ext bundled in system.
# This layout also supports physical installation; DSU is only a test transport.
KEEP_VNDK := true
$(call inherit-product, device/generic/common/gsi_arm64.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/aosp_base.mk)
$(call inherit-product, vendor/lineage/config/common_full_tablet_wifionly.mk)

PRODUCT_USE_DYNAMIC_PARTITION_SIZE := true
PRODUCT_ENFORCE_ARTIFACT_PATH_REQUIREMENTS :=
PRODUCT_CHARACTERISTICS := tablet

PRODUCT_NAME := lineage_100135925
PRODUCT_DEVICE := 100135925
PRODUCT_BRAND := onn
PRODUCT_MANUFACTURER := onn
PRODUCT_MODEL := 100135925

# Measured stock density; native display timing remains in stock vendor/DTBO.
PRODUCT_SYSTEM_PROPERTIES += ro.sf.lcd_density=160

# Match the verified stock profile selection. These services otherwise default
# to false; adapter ON alone only established GATT/ASHA initialization.
# Retained vendor explicitly disables PBAP/SAP; do not add unsupported profiles.
PRODUCT_SYSTEM_PROPERTIES += \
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

# Product defaults load after the inherited GSI system_ext debug defaults.
# Keep ADB authentication enabled, including the locally keyed guest profile.
PRODUCT_PRODUCT_PROPERTIES += ro.adb.secure=1

# Temporary authenticated DSU debugger before the normal adbd APEX is activated.
PRODUCT_PACKAGES += adbd_onn_early

# Retain panel/input settings, stock SystemUI doze and model power estimates.
# The OEM product overlay is replaced by this device framework overlay.
PRODUCT_PACKAGE_OVERLAYS := device/onn/100135925/overlay $(PRODUCT_PACKAGE_OVERLAYS)

# Focused hardware init: offline charger entry point and stock SKU Wi-Fi default.
PRODUCT_COPY_FILES += \
    device/onn/100135925/init/init.onn.charger.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.onn.charger.rc \
    device/onn/100135925/init/init.onn.wifi-country.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.onn.wifi-country.rc \
    device/onn/100135925/init/init.onn.dsu-stage-probe.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.onn.dsu-stage-probe.rc

PRODUCT_COPY_FILES += \
    device/onn/100135925/init/init.onn.dsu-debug.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.onn.dsu-debug.rc

# Stock vendor uses VNDK 31. Do not fetch unrelated historical snapshots.
PRODUCT_EXTRA_VNDK_VERSIONS := 31

# The product declares the current platform VNDK independently of vendor 31.
# Its real APEX is required for bootstrap linker namespace generation.
PRODUCT_PACKAGES += com.android.vndk.current

# Optional declarations for OEM endpoints retained in the exact stock vendor.
DEVICE_FRAMEWORK_COMPATIBILITY_MATRIX_FILE += device/onn/100135925/compatibility_matrix.xml

# Only system.img is an experiment deliverable. Never distribute generic vendor
# or boot artifacts, or offer an OTA assembled from this provisional target.
TARGET_NO_KERNEL_OVERRIDE := true
TARGET_FORCE_OTA_PACKAGE := false
TARGET_SKIP_OTA_PACKAGE := true
PRODUCT_BUILD_GENERIC_OTA_PACKAGE := false
PRODUCT_BUILD_SYSTEM_IMAGE := true
PRODUCT_BUILD_BOOT_IMAGE := false
PRODUCT_BUILD_RECOVERY_IMAGE := false
PRODUCT_BUILD_VENDOR_BOOT_IMAGE := false
PRODUCT_BUILD_INIT_BOOT_IMAGE := false
PRODUCT_BUILD_VENDOR_IMAGE := false
PRODUCT_BUILD_VBMETA_IMAGE := false
PRODUCT_BUILD_SUPER_PARTITION := false
PRODUCT_BUILD_SUPER_EMPTY_IMAGE := false
