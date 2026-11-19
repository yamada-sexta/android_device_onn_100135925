# SPDX-License-Identifier: Apache-2.0
PRODUCT_MAKEFILES := \
    $(LOCAL_DIR)/lineage_100135925.mk \
    $(LOCAL_DIR)/twrp_100135925.mk \
    $(LOCAL_DIR)/lineage_recovery_trial_100135925.mk \
    $(LOCAL_DIR)/lineage_recovery_100135925.mk

# The Android 16 target uses a different GSI board layout and release config.
ifneq (,$(wildcard build/make/target/board/gsi_arm64/BoardConfig.mk))
PRODUCT_MAKEFILES += $(LOCAL_DIR)/lineage_100135925_a16.mk
endif
ifneq (,$(wildcard vendor/lineage/release/release_configs/cp2a.textproto))
PRODUCT_MAKEFILES += $(LOCAL_DIR)/lineage_100135925_a17.mk
endif

COMMON_LUNCH_CHOICES := \
    lineage_100135925-ap2a-userdebug \
    lineage_100135925-onn_stock_spl-userdebug \
    twrp_100135925-onn_stock_spl-userdebug \
    lineage_recovery_trial_100135925-onn_stock_spl-userdebug \
    lineage_recovery_100135925-onn_stock_spl-userdebug
ifneq (,$(wildcard build/make/target/board/gsi_arm64/BoardConfig.mk))
COMMON_LUNCH_CHOICES += lineage_100135925_a16-bp4a-userdebug
endif
ifneq (,$(wildcard vendor/lineage/release/release_configs/cp2a.textproto))
COMMON_LUNCH_CHOICES += lineage_100135925_a17-cp2a-userdebug
endif
