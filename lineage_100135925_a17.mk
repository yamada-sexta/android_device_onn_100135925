# SPDX-License-Identifier: Apache-2.0
# Share the verified configuration layout for the retained-vendor tablet.
$(call inherit-product, device/onn/100135925/lineage_100135925_a16.mk)
PRODUCT_NAME := lineage_100135925_a17

# Stock 4.19 has no userfaultfd. Match dexpreopt to ART's concurrent copying collector.
PRODUCT_ENABLE_UFFD_GC := false

# Match Lineage's GSI release flag for the inherited configuration.
# The onn system image is defined by this product's Make package list.
BUILDING_LINEAGE_GSI := true

# These Blueprints define only host test targets and aggregate test bundles.
PRODUCT_SOURCE_ROOT_DIRS += \
    -cts/hostsidetests/devicepolicy/Android.bp \
    -platform_testing/Android.bp
$(call soong_config_set_bool,onn_100135925,skip_cts_package_manager_test,true)
$(call soong_config_set_bool,onn_100135925,skip_checkinput_bundle,true)
$(call soong_config_set_bool,onn_100135925,skip_legacy_sdk_sample_archive,true)

# This tablet does not install the Automotive framework APEX.
$(call soong_config_set_bool,onn_100135925,skip_car_framework_apex,true)

# Only the ARM guest variants are selected by this tablet product.
$(call soong_config_set_bool,onn_100135925,arm_microdroid_only,true)

# The stock kernel and vendor do not expose the Trusty VM test interfaces.
PRODUCT_SOURCE_ROOT_DIRS += -packages/modules/Virtualization/guest/trusty/test_vm/
$(call soong_config_set_bool,onn_100135925,skip_trusty_vm_tests,true)
# The product retains the stock trusted firmware.
$(call soong_config_set_bool,onn_100135925,skip_trusty_firmware_build,true)

$(call soong_config_set_bool,onn_100135925,stock_a17_bpf,true)

# Stock 4.19 has no block I/O cgroup controller.
$(call soong_config_set_bool,onn_100135925,stock_a17_cgroups,true)

# The stock kernel mounts the host Virtualization APEX as ext4.
$(call soong_config_set_bool,onn_100135925,stock_virt_apex_ext4,true)

# First native trials must preserve the installed userdata and its metadata.
$(call soong_config_set_bool,onn_100135925,preserve_storage_on_mount_failure,true)

ifeq ($(ONN_A17_CHECKPOINT_TRIAL),true)
$(call soong_config_set_bool,onn_100135925,hold_native_checkpoint,true)
# Observe the trial before userspace settings load. Product properties take precedence over ODM.
ifeq ($(TARGET_BUILD_VARIANT),userdebug)
PRODUCT_PRODUCT_PROPERTIES += persist.sys.usb.config=adb
endif
endif

ifeq ($(ONN_A17_NETWORK_TRIAL),true)
$(call soong_config_set_bool,onn_100135925,trace_native_bpf_failure,true)
endif

PRODUCT_PACKAGES += \
    onn_legacy_fcm5 \
    onn_legacy_fcm6_hals

# Default to ROTATION_90 landscape (front camera on top, power button top-left)
# while preserving portrait natural coordinates for touch, cameras, and power reveal.
PRODUCT_SYSTEM_PROPERTIES += \
    ro.bootanim.set_orientation_logical_0=ORIENTATION_90

PRODUCT_COPY_FILES += \
    device/onn/100135925/init/init.onn.persist.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.onn.persist.rc
