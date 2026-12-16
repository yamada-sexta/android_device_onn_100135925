/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * MT6768 / MT8786 (onn 100135925 / t402aa) Mali-G52 MC2 platform configuration
 * for Linux 6.12 (standalone, zero MTK GED/GPUEB/GPUFREQ dependency).
 */

#ifndef _MALI_KBASE_CONFIG_PLATFORM_H_
#define _MALI_KBASE_CONFIG_PLATFORM_H_

struct kbase_device;
struct devfreq_simple_ondemand_data;

#define POWER_MANAGEMENT_CALLBACKS (&pm_callbacks)
#define PLATFORM_FUNCS (&platform_funcs)
#define CLK_RATE_TRACE_OPS (&clk_rate_trace_ops)
#define DEFAULT_PM_GPU_POWEROFF_TICK_NS (1000000)
#define DEFAULT_PM_POWEROFF_TICK_SHADER (2)
#define AUTO_SUSPEND_DELAY (150)

extern struct kbase_pm_callback_conf pm_callbacks;
extern struct kbase_platform_funcs_conf platform_funcs;
extern struct kbase_clk_rate_trace_op_conf clk_rate_trace_ops;

int mt6768_t402aa_dvfs_set_rate(struct kbase_device *kbdev, unsigned long target_hz);
unsigned long mt6768_t402aa_dvfs_get_rate(struct kbase_device *kbdev);
struct devfreq_simple_ondemand_data *mt6768_t402aa_get_gov_data(struct kbase_device *kbdev);

#endif /* _MALI_KBASE_CONFIG_PLATFORM_H_ */
