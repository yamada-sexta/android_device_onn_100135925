# SPDX-License-Identifier: Apache-2.0
# Share the verified configuration layout for the retained-vendor tablet.
$(call inherit-product, device/onn/100135925/lineage_100135925_a16.mk)
PRODUCT_NAME := lineage_100135925_a17

# Match Lineage's GSI release flag for the inherited configuration.
# The onn system image is defined by this product's Make package list.
BUILDING_LINEAGE_GSI := true

# The root Blueprint defines only aggregate platform test bundles.
PRODUCT_SOURCE_ROOT_DIRS += -platform_testing/Android.bp

$(call soong_config_set_bool,onn_100135925,stock_a17_bpf,true)

PRODUCT_PACKAGES += \
    onn_legacy_fcm5 \
    onn_legacy_fcm6_hals
