# SPDX-License-Identifier: Apache-2.0
# Share the verified configuration layout for the retained-vendor tablet.
$(call inherit-product, device/onn/100135925/lineage_100135925_a16.mk)
PRODUCT_NAME := lineage_100135925_a17

$(call soong_config_set_bool,onn_100135925,stock_a17_bpf,true)

PRODUCT_PACKAGES += \
    onn_legacy_fcm5 \
    onn_legacy_fcm6_hals
