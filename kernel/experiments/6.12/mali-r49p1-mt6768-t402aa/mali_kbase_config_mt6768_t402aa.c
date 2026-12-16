// SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note
/*
 * Self-contained MT6768 / MT8786 (onn 100135925 / t402aa) platform glue
 * for ARM Mali-G52 MC2 (mali_kbase r49p1 JM UK 11.46) on Linux 6.12.
 *
 * Zero dependency on MediaTek gpueb, ged, gpufreq_v2_legacy, or aee_rr.
 * Matches live DT node mali@13040000:
 *   compatible = "mediatek,mt6768-mali", "mediatek,mt8186-mali", "arm,mali-bifrost";
 *   power-domains = <core0>, <core1>;
 *   mali-supply = <vgpu>;
 *   sram-supply = <vsram_gpu>;
 *   clocks = "core", "mfg_sel", "mfgpll_ck", "syspll_d3", "mfgpll";
 *   mfgcfg: "mediatek,mfgcfg" @ 0x13000000
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/devfreq.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/pm_opp.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>

#include <mali_kbase.h>
#include <mali_kbase_config.h>
#include <mali_kbase_defs.h>
#include <backend/gpu/mali_kbase_pm_internal.h>
#include "mali_kbase_config_platform.h"

/* MT6768 MFGCFG (0x13000000) registers */
#define MFG_ASYNC_CON			0x020
#define MFG_ASYNC_CON_1			0x024
#define MFG_GLOBAL_CON			0x0b0
#define MFG_QCHANNEL_CON		0x0b4
#define MFG_TIMESTAMP_CON		0x130
#define MFG_DEBUG_SEL			0x170
#define MFG_DEBUG_TOP			0x178

/* MT6768 VGPU / VSRAM_GPU coupled regulator bounds (uV) */
#define MT6768_GPU_VSRAM_MIN_UV		850000
#define MT6768_GPU_VSRAM_MAX_UV		1050000
#define MT6768_GPU_VGPU_MIN_UV		612500
#define MT6768_GPU_VGPU_MAX_UV		950000
#define MT6768_GPU_VOLT_DIFF_UV		100000
#define MT6768_GPU_VOLT_STEP_UV		237500
#define MT6768_GPU_PMIC_SETTLE_US	35
#define MT6768_GPU_INTER_VGPU_UV	650000	/* safe for syspll_d3 (364 MHz) parking */
#define MTK_DVFSRC_CMD_DRAM_REQUEST	3

#if IS_ENABLED(CONFIG_MTK_DVFSRC)
extern void mtk_dvfsrc_send_request(const struct device *dev, u32 cmd, u64 data);
#else
static inline void mtk_dvfsrc_send_request(const struct device *dev, u32 cmd, u64 data)
{
}
#endif

struct mt6768_gpu_opp {
	unsigned long freq_hz;
	int vgpu_uv;
	int vsram_uv;
};

/* MT6769T (Segment 0x0A) verified PTPOD + 12.5 mV GPU OPPs (299..950 MHz) */
static const struct mt6768_gpu_opp mt6768_gpu_opps[] = {
	{ 299000000UL, 625000, 850000 },
	{ 349000000UL, 631250, 850000 },
	{ 400000000UL, 643750, 850000 },
	{ 450000000UL, 662500, 850000 },
	{ 509000000UL, 675000, 850000 },
	{ 586000000UL, 706250, 850000 },
	{ 663000000UL, 731250, 850000 },
	{ 743000000UL, 756250, 856250 },
	{ 823000000UL, 787500, 887500 },
	{ 850000000UL, 793750, 893750 },
	{ 900000000UL, 825000, 925000 },
	{ 950000000UL, 856250, 956250 },
};

static const char *const mt6768_pd_names[2] = { "core0", "core1" };

/*
 * Lock hierarchy: always power_lock -> dvfs_lock (never the reverse).
 */
struct mt6768_t402aa_ctx {
	struct mutex power_lock;
	struct mutex dvfs_lock;

	void __iomem *mfgcfg_base;

	struct clk *clk_core;
	struct clk *clk_mfg_sel;
	struct clk *clk_mfgpll_ck;
	struct clk *clk_syspll_d3;
	struct clk *clk_mfgpll;

	struct regulator *vgpu;
	struct regulator *vsram;

	struct device *pd_devs[2];
	struct device_link *pd_links[2];

	struct device *dvfsrc_dev;

	bool hw_powered;
	bool rpm_active;
	bool first_power_on;
	bool dvfs_ready;
	bool opps_added;
	unsigned long cur_freq;
	int cur_dram_opp;

	struct devfreq_simple_ondemand_data gov_data;
};

static struct kbase_platform_config mt6768_t402aa_platform_config;

struct kbase_platform_config *kbase_get_platform_config(void)
{
	return &mt6768_t402aa_platform_config;
}

static const struct mt6768_gpu_opp *mt6768_find_opp(unsigned long freq_hz)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(mt6768_gpu_opps); i++) {
		if (mt6768_gpu_opps[i].freq_hz >= freq_hz)
			return &mt6768_gpu_opps[i];
	}
	return &mt6768_gpu_opps[ARRAY_SIZE(mt6768_gpu_opps) - 1];
}

static int mt6768_freq_to_dram_opp(unsigned long freq_hz)
{
	if (freq_hz >= 743000000UL)
		return 2; /* LP4X max (3200/3600 MT/s) */
	if (freq_hz >= 509000000UL)
		return 1; /* LP4X mid (2400 MT/s) */
	return 0;
}

static struct device *mt6768_get_dvfsrc(struct mt6768_t402aa_ctx *ctx)
{
	struct device_node *np;
	struct platform_device *pdev;

	if (ctx->dvfsrc_dev)
		return ctx->dvfsrc_dev;

	np = of_find_compatible_node(NULL, NULL, "mediatek,mt6768-dvfsrc");
	if (!np)
		return NULL;

	pdev = of_find_device_by_node(np);
	of_node_put(np);
	if (!pdev)
		return NULL;

	if (!platform_get_drvdata(pdev)) {
		put_device(&pdev->dev);
		return NULL;
	}

	ctx->dvfsrc_dev = &pdev->dev;
	return ctx->dvfsrc_dev;
}

static void mt6768_vote_dram_locked(struct mt6768_t402aa_ctx *ctx, int dram_opp)
{
	struct device *dvfsrc_dev;

	if (ctx->cur_dram_opp == dram_opp)
		return;

	dvfsrc_dev = mt6768_get_dvfsrc(ctx);
	if (!dvfsrc_dev)
		return;

	mtk_dvfsrc_send_request(dvfsrc_dev, MTK_DVFSRC_CMD_DRAM_REQUEST, dram_opp);
	ctx->cur_dram_opp = dram_opp;
}

static int mt6768_set_volt_pair(struct mt6768_t402aa_ctx *ctx,
				int target_vgpu, int target_vsram)
{
	int cur_vgpu = regulator_get_voltage(ctx->vgpu);
	int cur_vsram = regulator_get_voltage(ctx->vsram);
	int step, ret;

	if (cur_vgpu < 0 || cur_vsram < 0)
		return cur_vgpu < 0 ? cur_vgpu : cur_vsram;

	target_vgpu = clamp(target_vgpu, MT6768_GPU_VGPU_MIN_UV, MT6768_GPU_VGPU_MAX_UV);
	target_vsram = clamp(max(target_vsram, target_vgpu + MT6768_GPU_VOLT_DIFF_UV),
			     MT6768_GPU_VSRAM_MIN_UV, MT6768_GPU_VSRAM_MAX_UV);

	if (cur_vgpu == target_vgpu && cur_vsram == target_vsram)
		return 0;

	if (target_vgpu >= cur_vgpu) {
		for (step = 0; step < 16; step++) {
			int next_vsram = clamp(min(cur_vgpu + MT6768_GPU_VOLT_STEP_UV,
						   target_vsram),
					       MT6768_GPU_VSRAM_MIN_UV,
					       MT6768_GPU_VSRAM_MAX_UV);
			int next_vgpu;

			if (next_vsram != cur_vsram) {
				ret = regulator_set_voltage(ctx->vsram, next_vsram,
							    MT6768_GPU_VSRAM_MAX_UV);
				if (ret)
					return ret;
				cur_vsram = next_vsram;
			}

			next_vgpu = min(target_vgpu, cur_vsram - MT6768_GPU_VOLT_DIFF_UV);
			if (next_vgpu != cur_vgpu) {
				ret = regulator_set_voltage(ctx->vgpu, next_vgpu,
							    MT6768_GPU_VGPU_MAX_UV);
				if (ret)
					return ret;
				cur_vgpu = next_vgpu;
			}

			usleep_range(MT6768_GPU_PMIC_SETTLE_US,
				     MT6768_GPU_PMIC_SETTLE_US + 15);
			if (cur_vgpu >= target_vgpu && cur_vsram >= target_vsram)
				return 0;
		}
		return -ETIMEDOUT;
	} else {
		for (step = 0; step < 16; step++) {
			int next_vgpu = clamp(max(cur_vsram - MT6768_GPU_VOLT_STEP_UV,
						  target_vgpu),
					      MT6768_GPU_VGPU_MIN_UV,
					      MT6768_GPU_VGPU_MAX_UV);
			int next_vsram;

			if (next_vgpu != cur_vgpu) {
				ret = regulator_set_voltage(ctx->vgpu, next_vgpu,
							    MT6768_GPU_VGPU_MAX_UV);
				if (ret)
					return ret;
				cur_vgpu = next_vgpu;
			}

			next_vsram = clamp(cur_vgpu + MT6768_GPU_VOLT_DIFF_UV,
					   MT6768_GPU_VSRAM_MIN_UV,
					   MT6768_GPU_VSRAM_MAX_UV);
			if (next_vsram != cur_vsram) {
				ret = regulator_set_voltage(ctx->vsram, next_vsram,
							    MT6768_GPU_VSRAM_MAX_UV);
				if (ret)
					return ret;
				cur_vsram = next_vsram;
			}

			usleep_range(MT6768_GPU_PMIC_SETTLE_US,
				     MT6768_GPU_PMIC_SETTLE_US + 15);
			if (cur_vgpu <= target_vgpu && cur_vsram <= target_vsram)
				return 0;
		}
		return -ETIMEDOUT;
	}
}

int mt6768_t402aa_dvfs_set_rate(struct kbase_device *kbdev, unsigned long target_hz)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;
	const struct mt6768_gpu_opp *opp;
	int cur_vgpu, park_vgpu, park_vsram;
	int rate_ret, parent_ret;
	int ret = 0;

	if (!ctx || !ctx->dvfs_ready)
		return 0;

	opp = mt6768_find_opp(target_hz);

	mutex_lock(&ctx->dvfs_lock);
	if (READ_ONCE(ctx->cur_freq) == opp->freq_hz) {
		if (READ_ONCE(ctx->hw_powered))
			mt6768_vote_dram_locked(ctx,
				mt6768_freq_to_dram_opp(opp->freq_hz));
		goto out;
	}

	cur_vgpu = regulator_get_voltage(ctx->vgpu);
	if (cur_vgpu < 0) {
		ret = cur_vgpu;
		goto out;
	}

	/* Ensure VGPU/VSRAM cover both syspll_d3 (364 MHz) parking and target OPP. */
	park_vgpu = max3(cur_vgpu, opp->vgpu_uv, MT6768_GPU_INTER_VGPU_UV);
	park_vsram = max(MT6768_GPU_VSRAM_MIN_UV, park_vgpu + MT6768_GPU_VOLT_DIFF_UV);
	if (park_vgpu > cur_vgpu) {
		ret = mt6768_set_volt_pair(ctx, park_vgpu, park_vsram);
		if (ret) {
			WRITE_ONCE(ctx->cur_freq, 0);
			goto out;
		}
	}

	ret = clk_set_parent(ctx->clk_mfg_sel, ctx->clk_syspll_d3);
	if (ret) {
		WRITE_ONCE(ctx->cur_freq, 0);
		goto out;
	}

	rate_ret = clk_set_rate(ctx->clk_mfgpll, opp->freq_hz);
	parent_ret = clk_set_parent(ctx->clk_mfg_sel, ctx->clk_mfgpll_ck);
	if (parent_ret || rate_ret) {
		/* Keep safe elevated rails and invalidate cache on clock failure. */
		WRITE_ONCE(ctx->cur_freq, 0);
		dev_err(kbdev->dev,
			"mt6768: DVFS clk switch to %lu Hz failed (rate=%d parent=%d)\n",
			opp->freq_hz, rate_ret, parent_ret);
		ret = parent_ret ? parent_ret : rate_ret;
		goto out;
	}

	if (opp->vgpu_uv < park_vgpu) {
		ret = mt6768_set_volt_pair(ctx, opp->vgpu_uv, opp->vsram_uv);
		if (ret) {
			/* Hardware clock is already at opp->freq_hz, rails failed to settle. */
			WRITE_ONCE(ctx->cur_freq, 0);
			goto out;
		}
	}

	WRITE_ONCE(ctx->cur_freq, opp->freq_hz);
	if (READ_ONCE(ctx->hw_powered))
		mt6768_vote_dram_locked(ctx, mt6768_freq_to_dram_opp(opp->freq_hz));
out:
	mutex_unlock(&ctx->dvfs_lock);
	return ret;
}

unsigned long mt6768_t402aa_dvfs_get_rate(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev ? kbdev->platform_context : NULL;
	unsigned long freq;

	if (!ctx)
		return 0;

	freq = READ_ONCE(ctx->cur_freq);
	if (freq)
		return freq;

	if (ctx->clk_mfgpll)
		return clk_get_rate(ctx->clk_mfgpll);

	return ctx->clk_core ? clk_get_rate(ctx->clk_core) : 0;
}

struct devfreq_simple_ondemand_data *mt6768_t402aa_get_gov_data(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev ? kbdev->platform_context : NULL;

	return ctx ? &ctx->gov_data : NULL;
}

static void mt6768_enable_mfg_internal_cg(struct mt6768_t402aa_ctx *ctx)
{
	u32 val;

	if (!ctx->mfgcfg_base)
		return;

	/* MFG_GLOBAL_CON (0x130000b0) bits [8] and [10] = 0 */
	val = readl(ctx->mfgcfg_base + MFG_GLOBAL_CON);
	val &= ~((1U << 8) | (1U << 10));
	writel(val, ctx->mfgcfg_base + MFG_GLOBAL_CON);

	/* MFG_ASYNC_CON (0x13000020) bits [25:22] = 0xF */
	val = readl(ctx->mfgcfg_base + MFG_ASYNC_CON);
	val |= (0xFU << 22);
	writel(val, ctx->mfgcfg_base + MFG_ASYNC_CON);

	/* MFG_ASYNC_CON_1 (0x13000024) bit [0] = 1 */
	val = readl(ctx->mfgcfg_base + MFG_ASYNC_CON_1);
	val |= 1U;
	writel(val, ctx->mfgcfg_base + MFG_ASYNC_CON_1);

	/* MFG_TIMESTAMP_CON (0x13000130) = 0x3 (enable GPU TIMESTAMP counter) */
	writel(0x00000003U, ctx->mfgcfg_base + MFG_TIMESTAMP_CON);
}

static void mt6768_check_mfg_idle(struct kbase_device *kbdev, struct mt6768_t402aa_ctx *ctx)
{
	u32 val = 0;
	int err;

	if (!ctx->mfgcfg_base)
		return;

	/* MFG_QCHANNEL_CON (0x130000b4) bit [1:0] = 0x1 */
	writel(0x00000001U, ctx->mfgcfg_base + MFG_QCHANNEL_CON);
	/* MFG_DEBUG_SEL (0x13000170) bit [7:0] = 0x03 */
	writel(0x00000003U, ctx->mfgcfg_base + MFG_DEBUG_SEL);

	/* Poll MFG_DEBUG_TOP (0x13000178) bit 2 == 1 (GPU BUS idle) */
	err = readl_poll_timeout(ctx->mfgcfg_base + MFG_DEBUG_TOP, val,
				 (val & 0x4U) == 0x4U, 10, 50000);
	if (err)
		dev_warn(kbdev->dev, "mt6768: MFG bus-idle timeout (0x178=0x%08x)\n", val);
}

static int mt6768_hw_power_on_locked(struct kbase_device *kbdev, struct mt6768_t402aa_ctx *ctx)
{
	int err;

	if (!ctx->hw_powered) {
		err = clk_prepare_enable(ctx->clk_core);
		if (err) {
			dev_err(kbdev->dev, "mt6768: failed to enable core clk: %d\n", err);
			return err;
		}
		mt6768_enable_mfg_internal_cg(ctx);
		WRITE_ONCE(ctx->hw_powered, true);
	}

	if (ctx->dvfs_ready) {
		mutex_lock(&ctx->dvfs_lock);
		mt6768_vote_dram_locked(ctx,
			mt6768_freq_to_dram_opp(READ_ONCE(ctx->cur_freq)));
		mutex_unlock(&ctx->dvfs_lock);
	}

	return 0;
}

static void mt6768_hw_power_off_locked(struct kbase_device *kbdev, struct mt6768_t402aa_ctx *ctx)
{
	if (ctx->hw_powered) {
		mt6768_check_mfg_idle(kbdev, ctx);
		clk_disable_unprepare(ctx->clk_core);
		WRITE_ONCE(ctx->hw_powered, false);
	}

	if (ctx->dvfs_ready) {
		mutex_lock(&ctx->dvfs_lock);
		mt6768_vote_dram_locked(ctx, 0);
		mutex_unlock(&ctx->dvfs_lock);
	}
}

static int pm_callback_power_on(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;
	int ret = 1; /* Assume GPU state lost unless runtime PM stayed active */
	int error;
	unsigned long flags;

	spin_lock_irqsave(&kbdev->hwaccess_lock, flags);
	WARN_ON(kbdev->pm.backend.gpu_powered);
	spin_unlock_irqrestore(&kbdev->hwaccess_lock, flags);

#ifdef KBASE_PM_RUNTIME
	error = pm_runtime_get_sync(kbdev->dev);
	if (error < 0) {
		dev_err(kbdev->dev, "mt6768: pm_runtime_get_sync failed: %d\n", error);
		pm_runtime_put_noidle(kbdev->dev);
		if (ctx) {
			int hw_err;

			mutex_lock(&ctx->power_lock);
			ctx->rpm_active = false;
			hw_err = mt6768_hw_power_on_locked(kbdev, ctx);
			if (hw_err)
				dev_err(kbdev->dev,
					"mt6768: fallback hw power on failed: %d\n", hw_err);
			ctx->first_power_on = false;
			mutex_unlock(&ctx->power_lock);
		}
		return 1;
	}
	if (ctx) {
		mutex_lock(&ctx->power_lock);
		ctx->rpm_active = true;
		if (error == 1) {
			if (!ctx->hw_powered) {
				if (mt6768_hw_power_on_locked(kbdev, ctx))
					dev_err(kbdev->dev,
						"mt6768: RPM_ACTIVE resync power-on failed\n");
				ctx->first_power_on = false;
				ret = 1;
			} else if (ctx->first_power_on) {
				ctx->first_power_on = false;
				ret = 1;
			} else {
				ret = 0;
			}
		} else {
			ctx->first_power_on = false;
			ret = 1;
		}
		mutex_unlock(&ctx->power_lock);
	} else {
		ret = (error == 1) ? 0 : 1;
	}
#else
	if (ctx) {
		mutex_lock(&ctx->power_lock);
		mt6768_hw_power_on_locked(kbdev, ctx);
		ctx->first_power_on = false;
		mutex_unlock(&ctx->power_lock);
	}
#endif

	return ret;
}

static void pm_callback_power_off(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;
	unsigned long flags;

	spin_lock_irqsave(&kbdev->hwaccess_lock, flags);
	WARN_ON(kbdev->pm.backend.gpu_powered);
	spin_unlock_irqrestore(&kbdev->hwaccess_lock, flags);

#ifdef KBASE_PM_RUNTIME
	if (ctx) {
		bool had_rpm;

		mutex_lock(&ctx->power_lock);
		had_rpm = ctx->rpm_active;
		ctx->rpm_active = false;
		if (!had_rpm)
			mt6768_hw_power_off_locked(kbdev, ctx);
		mutex_unlock(&ctx->power_lock);

		if (had_rpm) {
			pm_runtime_mark_last_busy(kbdev->dev);
			pm_runtime_put_autosuspend(kbdev->dev);
		}
	} else {
		pm_runtime_mark_last_busy(kbdev->dev);
		pm_runtime_put_autosuspend(kbdev->dev);
	}
#else
	if (ctx) {
		mutex_lock(&ctx->power_lock);
		mt6768_hw_power_off_locked(kbdev, ctx);
		mutex_unlock(&ctx->power_lock);
	}
#endif
}

#ifdef KBASE_PM_RUNTIME
static int kbase_device_runtime_init(struct kbase_device *kbdev)
{
	int ret;

	pm_runtime_set_autosuspend_delay(kbdev->dev, AUTO_SUSPEND_DELAY);
	pm_runtime_use_autosuspend(kbdev->dev);

	ret = pm_runtime_set_active(kbdev->dev);
	if (ret) {
		dev_warn(kbdev->dev, "mt6768: pm_runtime_set_active failed: %d\n", ret);
		pm_runtime_dont_use_autosuspend(kbdev->dev);
		return ret;
	}
	pm_runtime_enable(kbdev->dev);

	if (!pm_runtime_enabled(kbdev->dev)) {
		dev_warn(kbdev->dev, "mt6768: pm_runtime not enabled\n");
		ret = -EINVAL;
		goto err_disable;
	}
	if (atomic_read(&kbdev->dev->power.usage_count)) {
		dev_warn(kbdev->dev, "mt6768: unexpected runtime usage_count %d\n",
			 atomic_read(&kbdev->dev->power.usage_count));
		ret = -EINVAL;
		goto err_disable;
	}

	return 0;

err_disable:
	pm_runtime_dont_use_autosuspend(kbdev->dev);
	pm_runtime_disable(kbdev->dev);
	return ret;
}

static void kbase_device_runtime_disable(struct kbase_device *kbdev)
{
	pm_runtime_dont_use_autosuspend(kbdev->dev);
	pm_runtime_disable(kbdev->dev);
}
#endif /* KBASE_PM_RUNTIME */

static int pm_callback_runtime_on(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;
	int ret = 0;

	if (!ctx)
		return 0;

	mutex_lock(&ctx->power_lock);
	ret = mt6768_hw_power_on_locked(kbdev, ctx);
	mutex_unlock(&ctx->power_lock);

	return ret;
}

static void pm_callback_runtime_off(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;

	if (!ctx)
		return;

	mutex_lock(&ctx->power_lock);
	mt6768_hw_power_off_locked(kbdev, ctx);
	mutex_unlock(&ctx->power_lock);
}

static void pm_callback_suspend(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;

	if (!ctx)
		return;

	/*
	 * System s2idle suspend runs with device_prepare() holding a runtime PM
	 * usage_count, so pm_runtime_suspend() would return -EAGAIN. Explicitly
	 * gate clk_core, drop DRAM vote, and park GPU OPP at min voltage before
	 * s2idle; pm_callback_resume()/pm_callback_power_on() resync on wake.
	 */
	mutex_lock(&ctx->power_lock);
	mt6768_hw_power_off_locked(kbdev, ctx);
	mutex_unlock(&ctx->power_lock);

	if (ctx->dvfs_ready)
		mt6768_t402aa_dvfs_set_rate(kbdev, mt6768_gpu_opps[0].freq_hz);
}

static void pm_callback_resume(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;

	if (!ctx)
		return;

	mutex_lock(&ctx->power_lock);
	if (ctx->rpm_active && !ctx->hw_powered)
		mt6768_hw_power_on_locked(kbdev, ctx);
	mutex_unlock(&ctx->power_lock);
}

struct kbase_pm_callback_conf pm_callbacks = {
	.power_on_callback = pm_callback_power_on,
	.power_off_callback = pm_callback_power_off,
	.power_suspend_callback = pm_callback_suspend,
	.power_resume_callback = pm_callback_resume,
#ifdef KBASE_PM_RUNTIME
	.power_runtime_init_callback = kbase_device_runtime_init,
	.power_runtime_term_callback = kbase_device_runtime_disable,
	.power_runtime_on_callback = pm_callback_runtime_on,
	.power_runtime_off_callback = pm_callback_runtime_off,
#else
	.power_runtime_init_callback = NULL,
	.power_runtime_term_callback = NULL,
	.power_runtime_on_callback = NULL,
	.power_runtime_off_callback = NULL,
#endif
	.power_runtime_gpu_idle_callback = NULL,
	.power_runtime_gpu_active_callback = NULL,
};

static void mt6768_pm_domain_fini(struct mt6768_t402aa_ctx *ctx)
{
	int i;

	for (i = 1; i >= 0; i--) {
		if (ctx->pd_links[i]) {
			device_link_del(ctx->pd_links[i]);
			ctx->pd_links[i] = NULL;
		}
		if (ctx->pd_devs[i]) {
			dev_pm_domain_detach(ctx->pd_devs[i], true);
			ctx->pd_devs[i] = NULL;
		}
	}
}

static int mt6768_pm_domain_init(struct device *dev, struct mt6768_t402aa_ctx *ctx)
{
	int i, err;

	for (i = 0; i < 2; i++) {
		ctx->pd_devs[i] = dev_pm_domain_attach_by_name(dev, mt6768_pd_names[i]);
		if (IS_ERR_OR_NULL(ctx->pd_devs[i])) {
			err = PTR_ERR(ctx->pd_devs[i]) ? : -ENODATA;
			ctx->pd_devs[i] = NULL;
			dev_err(dev, "mt6768: failed to attach pm-domain %s: %d\n",
				mt6768_pd_names[i], err);
			goto err_pd;
		}

		ctx->pd_links[i] = device_link_add(dev, ctx->pd_devs[i],
						   DL_FLAG_PM_RUNTIME |
						   DL_FLAG_STATELESS |
						   DL_FLAG_RPM_ACTIVE);
		if (!ctx->pd_links[i]) {
			dev_err(dev, "mt6768: failed to add device link for %s\n",
				mt6768_pd_names[i]);
			err = -ENODEV;
			goto err_pd;
		}
	}

	return 0;

err_pd:
	mt6768_pm_domain_fini(ctx);
	return err;
}

static void mt6768_platform_term(struct kbase_device *kbdev)
{
	struct mt6768_t402aa_ctx *ctx = kbdev->platform_context;

	if (!ctx)
		return;

	mutex_lock(&ctx->power_lock);
	mt6768_hw_power_off_locked(kbdev, ctx);
	mutex_unlock(&ctx->power_lock);

	mt6768_pm_domain_fini(ctx);

	if (ctx->opps_added) {
		dev_pm_opp_remove_all_dynamic(kbdev->dev);
		ctx->opps_added = false;
	}

	if (ctx->dvfsrc_dev) {
		if (ctx->cur_dram_opp > 0)
			mtk_dvfsrc_send_request(ctx->dvfsrc_dev,
						MTK_DVFSRC_CMD_DRAM_REQUEST, 0);
		put_device(ctx->dvfsrc_dev);
		ctx->dvfsrc_dev = NULL;
	}

	if (ctx->dvfs_ready) {
		clk_disable_unprepare(ctx->clk_mfg_sel);
		clk_disable_unprepare(ctx->clk_syspll_d3);
		clk_disable_unprepare(ctx->clk_mfgpll);
		regulator_disable(ctx->vgpu);
		regulator_disable(ctx->vsram);
		ctx->dvfs_ready = false;
	}

	kbdev->clocks[0] = NULL;
	kbdev->nr_clocks = 0;

	if (ctx->clk_mfgpll)
		clk_put(ctx->clk_mfgpll);
	if (ctx->clk_syspll_d3)
		clk_put(ctx->clk_syspll_d3);
	if (ctx->clk_mfgpll_ck)
		clk_put(ctx->clk_mfgpll_ck);
	if (ctx->clk_mfg_sel)
		clk_put(ctx->clk_mfg_sel);
	if (ctx->clk_core)
		clk_put(ctx->clk_core);

	if (ctx->vsram)
		regulator_put(ctx->vsram);
	if (ctx->vgpu)
		regulator_put(ctx->vgpu);

	if (ctx->mfgcfg_base)
		iounmap(ctx->mfgcfg_base);

	kbdev->platform_context = NULL;
	kfree(ctx);
}

static int mt6768_platform_init(struct kbase_device *kbdev)
{
	struct device *dev = kbdev->dev;
	struct device_node *np;
	struct mt6768_t402aa_ctx *ctx;
	unsigned long init_hz;
	size_t i;
	int err;

	ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	mutex_init(&ctx->power_lock);
	mutex_init(&ctx->dvfs_lock);
	ctx->cur_dram_opp = -1;
	ctx->first_power_on = true;
	ctx->gov_data.upthreshold = 35;
	ctx->gov_data.downdifferential = 10;
	kbdev->platform_context = ctx;

	/* Map mediatek,mfgcfg (0x13000000) */
	np = of_find_compatible_node(NULL, NULL, "mediatek,mfgcfg");
	if (!np)
		np = of_find_compatible_node(NULL, NULL, "mediatek,mt6768-mfgcfg");
	if (np) {
		ctx->mfgcfg_base = of_iomap(np, 0);
		of_node_put(np);
	}
	if (!ctx->mfgcfg_base) {
		dev_err(dev, "mt6768: failed to map mediatek,mfgcfg (0x13000000)\n");
		err = -ENODEV;
		goto err_term;
	}

	/* Acquire clocks from DT */
	ctx->clk_core = clk_get(dev, "core");
	if (IS_ERR(ctx->clk_core)) {
		err = PTR_ERR(ctx->clk_core);
		ctx->clk_core = NULL;
		goto err_term;
	}

	ctx->clk_mfg_sel = clk_get_optional(dev, "mfg_sel");
	if (IS_ERR(ctx->clk_mfg_sel)) {
		err = PTR_ERR(ctx->clk_mfg_sel);
		ctx->clk_mfg_sel = NULL;
		goto err_term;
	}
	ctx->clk_mfgpll_ck = clk_get_optional(dev, "mfgpll_ck");
	if (IS_ERR(ctx->clk_mfgpll_ck)) {
		err = PTR_ERR(ctx->clk_mfgpll_ck);
		ctx->clk_mfgpll_ck = NULL;
		goto err_term;
	}
	ctx->clk_syspll_d3 = clk_get_optional(dev, "syspll_d3");
	if (IS_ERR(ctx->clk_syspll_d3)) {
		err = PTR_ERR(ctx->clk_syspll_d3);
		ctx->clk_syspll_d3 = NULL;
		goto err_term;
	}
	ctx->clk_mfgpll = clk_get_optional(dev, "mfgpll");
	if (IS_ERR(ctx->clk_mfgpll)) {
		err = PTR_ERR(ctx->clk_mfgpll);
		ctx->clk_mfgpll = NULL;
		goto err_term;
	}

	/* Acquire VGPU & VSRAM_GPU regulators */
	ctx->vgpu = regulator_get_optional(dev, "mali");
	if (IS_ERR(ctx->vgpu)) {
		err = PTR_ERR(ctx->vgpu);
		ctx->vgpu = NULL;
		goto err_term;
	}
	ctx->vsram = regulator_get_optional(dev, "sram");
	if (IS_ERR(ctx->vsram)) {
		err = PTR_ERR(ctx->vsram);
		ctx->vsram = NULL;
		goto err_term;
	}

	/* Bring up DVFS supplies, clocks, and 12 PTPOD + 12.5 mV OPPs */
	if (ctx->vgpu && ctx->vsram && ctx->clk_mfg_sel && ctx->clk_mfgpll_ck &&
	    ctx->clk_syspll_d3 && ctx->clk_mfgpll) {
		err = regulator_enable(ctx->vsram);
		if (err)
			goto err_term;
		err = regulator_enable(ctx->vgpu);
		if (err) {
			regulator_disable(ctx->vsram);
			goto err_term;
		}
		err = clk_prepare_enable(ctx->clk_mfgpll);
		if (err) {
			regulator_disable(ctx->vgpu);
			regulator_disable(ctx->vsram);
			goto err_term;
		}
		err = clk_prepare_enable(ctx->clk_syspll_d3);
		if (err) {
			clk_disable_unprepare(ctx->clk_mfgpll);
			regulator_disable(ctx->vgpu);
			regulator_disable(ctx->vsram);
			goto err_term;
		}
		err = clk_prepare_enable(ctx->clk_mfg_sel);
		if (err) {
			clk_disable_unprepare(ctx->clk_syspll_d3);
			clk_disable_unprepare(ctx->clk_mfgpll);
			regulator_disable(ctx->vgpu);
			regulator_disable(ctx->vsram);
			goto err_term;
		}
		ctx->dvfs_ready = true;

		for (i = 0; i < ARRAY_SIZE(mt6768_gpu_opps); i++) {
			err = dev_pm_opp_add(dev, mt6768_gpu_opps[i].freq_hz,
					     mt6768_gpu_opps[i].vgpu_uv);
			if (err) {
				dev_err(dev, "mt6768: dev_pm_opp_add(%lu) failed: %d\n",
					mt6768_gpu_opps[i].freq_hz, err);
				goto err_term;
			}
			ctx->opps_added = true;
		}

		init_hz = mt6768_gpu_opps[2].freq_hz; /* 400 MHz safe boot OPP */
		err = mt6768_t402aa_dvfs_set_rate(kbdev, init_hz);
		if (err) {
			dev_err(dev, "mt6768: initial OPP %lu Hz failed: %d\n", init_hz, err);
			goto err_term;
		}

		kbdev->clocks[0] = ctx->clk_mfgpll;
		kbdev->nr_clocks = 1;
	} else {
		dev_warn(dev, "mt6768: DVFS DT clocks/supplies incomplete, running fixed clock\n");
		kbdev->clocks[0] = ctx->clk_core;
		kbdev->nr_clocks = 1;
	}

	/* Attach core0 + core1 MTCMOS power domains (powers them on via DL_FLAG_RPM_ACTIVE) */
	err = mt6768_pm_domain_init(dev, ctx);
	if (err)
		goto err_term;

	/* Enable core BG3D clock + MFGCFG internal CG + TIMESTAMP before GPU register probe */
	mutex_lock(&ctx->power_lock);
	err = mt6768_hw_power_on_locked(kbdev, ctx);
	mutex_unlock(&ctx->power_lock);
	if (err)
		goto err_term;

	dev_info(dev, "mt6768_t402aa Mali-G52 platform init ok (freq=%lu MHz, vgpu=%d uV, vsram=%d uV)\n",
		 ctx->cur_freq / 1000000UL,
		 ctx->vgpu ? regulator_get_voltage(ctx->vgpu) : 0,
		 ctx->vsram ? regulator_get_voltage(ctx->vsram) : 0);
	return 0;

err_term:
	mt6768_platform_term(kbdev);
	return err;
}

struct kbase_platform_funcs_conf platform_funcs = {
	.platform_init_func = mt6768_platform_init,
	.platform_term_func = mt6768_platform_term,
};
