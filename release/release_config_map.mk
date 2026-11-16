# SPDX-License-Identifier: Apache-2.0
# Explicit compatibility experiment; the normal ap2a release stays unchanged.
local_dir := $(dir $(lastword $(MAKEFILE_LIST)))

$(call declare-release-config,onn_stock_spl,$(local_dir)stock_spl.scl,ap2a)

local_dir :=
