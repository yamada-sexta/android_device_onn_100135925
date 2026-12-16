// SPDX-License-Identifier: GPL-2.0
/*
 * MT6768/MT8786 (onn t402aa, Segment 0x0A / G75) CPUfreq DVFS driver for Linux 6.12.
 *
 * Implements the stock MT6768 two-cluster (Little A55 cpu0..5 + CCI on
 * vproc12/vsram_proc12, Big A75 cpu6..7 on vproc11/vsram_proc11) PLL and
 * SRAM-tracking voltage transitions verified against the tablet's 4.19 kernel.
 */

#include <linux/cpufreq.h>
#include <linux/cpumask.h>
#include <linux/cpu.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/math64.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/pm_opp.h>
#include <linux/regulator/consumer.h>

#define ARMPLL_L_CON1_OFS	0x020c	/* Big cluster (cpu6..7) */
#define ARMPLL_LL_CON1_OFS	0x021c	/* Little cluster (cpu0..5) */
#define CCIPLL_CON1_OFS		0x022c	/* CCI bus */

#define CKDIV1_LL_CFG_OFS	0xa2a0
#define CKDIV1_L_CFG_OFS	0xa2a4
#define CKDIV1_CCI_CFG_OFS	0xa2e0

#define PLL_DDS_MASK		GENMASK(21, 0)
#define PLL_POSDIV_SHIFT	24
#define PLL_POSDIV_MASK		GENMASK(26, 24)
#define PLL_PCW_CHG_BIT		BIT(31)

#define CKDIV1_MUX_SHIFT	9
#define CKDIV1_MUX_MASK		GENMASK(10, 9)
#define CKDIV1_DIV_SHIFT	17
#define CKDIV1_DIV_MASK		GENMASK(21, 17)
#define CKDIV1_DIV_1		8

#define VSRAM_MIN_UV		850000
#define VSRAM_MAX_UV		1125000	/* exact MT6358 6250 uV step (matches 4.19 1120mV + 6.25mV) */
#define VPROC_MIN_UV		600000
#define VPROC_MAX_UV		1025000	/* preserves VSRAM_MAX_UV - VPROC >= 100 mV */
#define VSRAM_VPROC_DIFF_UV	100000
#define VSRAM_VPROC_STEP_UV	237500	/* MAX_DIFF (262.5mV) - 25mV margin */

#define PLL_SETTLE_US		30
#define POSDIV_SETTLE_US	2
#define PMIC_SETTLE_US		60

struct mt6768_opp_entry {
	unsigned int freq_khz;
	unsigned int volt_uv;
	u8 pos_div;
};

/*
 * Segment 0x0A (MT6769T / G75) stock 4.19 PTPOD-calibrated OPPs + 12.5 mV margin,
 * ascending frequency. Guarantees VSRAM - VPROC >= 100 mV across all 16 OPPs
 * (including 2.0 GHz @ 1025 mV / 1125 mV VSRAM) and exact 6250 uV MT6358 steps.
 */
static const struct mt6768_opp_entry mt6768_ll_opps[] = {
	{  500000, 662500, 4 },
	{  774000, 662500, 4 },
	{  850000, 681250, 4 },
	{  900000, 693750, 2 },
	{  950000, 712500, 2 },
	{  999000, 725000, 2 },
	{ 1050000, 743750, 2 },
	{ 1100000, 762500, 2 },
	{ 1175000, 787500, 2 },
	{ 1275000, 812500, 2 },
	{ 1325000, 831250, 2 },
	{ 1375000, 843750, 2 },
	{ 1450000, 868750, 2 },
	{ 1500000, 887500, 2 },
	{ 1625000, 931250, 2 },
	{ 1800000, 975000, 1 },
};

static const struct mt6768_opp_entry mt6768_cci_opps[] = {
	{  500000, 662500, 4 },
	{  558000, 662500, 4 },
	{  593000, 675000, 4 },
	{  628000, 693750, 4 },
	{  663000, 706250, 4 },
	{  698000, 718750, 4 },
	{  733000, 737500, 4 },
	{  768000, 756250, 2 },
	{  821000, 781250, 2 },
	{  856000, 793750, 2 },
	{  909000, 818750, 2 },
	{  961000, 837500, 2 },
	{ 1014000, 862500, 2 },
	{ 1049000, 881250, 2 },
	{ 1120000, 912500, 2 },
	{ 1277000, 975000, 2 },
};

static const struct mt6768_opp_entry mt6768_l_opps[] = {
	{  850000,  662500, 2 },
	{  909000,  681250, 2 },
	{  998000,  706250, 2 },
	{ 1087000,  737500, 2 },
	{ 1176000,  762500, 2 },
	{ 1295000,  800000, 2 },
	{ 1354000,  818750, 2 },
	{ 1443000,  850000, 2 },
	{ 1532000,  875000, 2 },
	{ 1621000,  906250, 1 },
	{ 1710000,  937500, 1 },
	{ 1800000,  962500, 1 },
	{ 1850000,  981250, 1 },
	{ 1900000,  993750, 1 },
	{ 1950000, 1012500, 1 },
	{ 2000000, 1025000, 1 },
};

struct mt6768_cluster {
	const char *name;
	struct mt6768_cpufreq_drv *drv;
	void __iomem *pll_con1;
	void __iomem *ckdiv1_cfg;
	void __iomem *cci_con1;
	void __iomem *cci_ckdiv1;
	struct regulator *vproc;
	struct regulator *vsram;
	const struct mt6768_opp_entry *opps;
	const struct mt6768_opp_entry *cci_opps;
	unsigned int num_opps;
	struct cpufreq_frequency_table *freq_table;
	unsigned int cur_idx;
	bool state_valid;
	bool is_big;
	bool has_cci;
};

struct mt6768_cpufreq_drv {
	struct device *dev;
	struct mutex dvfs_lock; /* serializes Little, Big, CCIPLL, and shared VPROC12 */
	void __iomem *apmixed_base;
	void __iomem *mcucfg_base;
	struct mt6768_cluster clusters[2]; /* 0 = Little (0..5), 1 = Big (6..7) */
	unsigned int cci_idx;
};

static struct mt6768_cpufreq_drv *g_cpufreq;

static unsigned int mt6768_pll_to_clk(unsigned int pll_khz, u32 ckdiv1)
{
	switch (ckdiv1) {
	case 8:
		return pll_khz;
	case 9:
		return pll_khz * 3 / 4;
	case 10:
		return pll_khz / 2;
	case 11:
		return pll_khz / 4;
	default:
		return pll_khz;
	}
}

static unsigned int mt6768_read_pll_khz(void __iomem *con1_reg,
					void __iomem *ckdiv_reg)
{
	u32 con1 = readl(con1_reg);
	u32 ckdiv = (readl(ckdiv_reg) & CKDIV1_DIV_MASK) >> CKDIV1_DIV_SHIFT;
	u32 posdiv_sel = (con1 & PLL_POSDIV_MASK) >> PLL_POSDIV_SHIFT;
	u32 dds = con1 & PLL_DDS_MASK;
	u64 freq_khz;

	freq_khz = ((u64)dds * 26000ULL) >> 14;
	if (posdiv_sel < 5)
		freq_khz >>= posdiv_sel;

	return mt6768_pll_to_clk((unsigned int)freq_khz, ckdiv);
}

static u8 mt6768_get_posdiv(void __iomem *con1_reg)
{
	u32 sel = (readl(con1_reg) & PLL_POSDIV_MASK) >> PLL_POSDIV_SHIFT;

	return sel == 0 ? 1 : (sel == 1 ? 2 : (sel == 2 ? 4 : 1));
}

static void mt6768_write_posdiv(void __iomem *con1_reg, u8 pos_div)
{
	u32 sel = (pos_div == 1) ? 0 : (pos_div == 2 ? 1 : 2);
	u32 val = readl(con1_reg);

	val &= ~PLL_POSDIV_MASK;
	val |= (sel << PLL_POSDIV_SHIFT);
	writel(val, con1_reg);
	udelay(POSDIV_SETTLE_US);
}

static void mt6768_set_pll_rate(void __iomem *con1_reg,
				void __iomem *ckdiv_reg,
				unsigned int target_khz, u8 target_posdiv)
{
	u8 cur_posdiv = mt6768_get_posdiv(con1_reg);
	u32 ckdiv = (readl(ckdiv_reg) & CKDIV1_DIV_MASK) >> CKDIV1_DIV_SHIFT;
	u64 vco_khz = (u64)target_khz * target_posdiv;
	u32 dds = (u32)div_u64(vco_khz << 14, 26000) & PLL_DDS_MASK;
	u32 val;

	/* Divide down first so VCO increase never overshoots output rate. */
	if (cur_posdiv < target_posdiv)
		mt6768_write_posdiv(con1_reg, target_posdiv);

	val = (readl(con1_reg) & ~PLL_DDS_MASK) | dds;
	writel(val | PLL_PCW_CHG_BIT, con1_reg);
	udelay(PLL_SETTLE_US);

	/* Multiply up only after VCO has settled at lower target frequency. */
	if (cur_posdiv > target_posdiv)
		mt6768_write_posdiv(con1_reg, target_posdiv);

	if (ckdiv != CKDIV1_DIV_1) {
		u32 div_reg = readl(ckdiv_reg);

		div_reg &= ~CKDIV1_DIV_MASK;
		div_reg |= (CKDIV1_DIV_1 << CKDIV1_DIV_SHIFT);
		writel(div_reg, ckdiv_reg);
	}
}

static int mt6768_set_volt_pair(struct mt6768_cluster *cl, int target_vproc)
{
	int cur_vproc = regulator_get_voltage(cl->vproc);
	int cur_vsram = regulator_get_voltage(cl->vsram);
	int target_vsram;
	int step, ret;

	if (cur_vproc < 0 || cur_vsram < 0)
		return cur_vproc < 0 ? cur_vproc : cur_vsram;

	target_vproc = clamp(target_vproc, VPROC_MIN_UV, VPROC_MAX_UV);
	target_vsram = clamp(target_vproc + VSRAM_VPROC_DIFF_UV,
			     VSRAM_MIN_UV, VSRAM_MAX_UV);

	if (cur_vproc == target_vproc && cur_vsram == target_vsram)
		return 0;

	if (target_vproc >= cur_vproc) {
		/* Ramp UP: always raise VSRAM first, keeping VSRAM - VPROC <= 237.5 mV. */
		for (step = 0; step < 16; step++) {
			int next_vsram = min(cur_vproc + VSRAM_VPROC_STEP_UV,
					     target_vsram);
			int next_vproc;

			next_vsram = clamp(next_vsram, VSRAM_MIN_UV, VSRAM_MAX_UV);
			if (next_vsram != cur_vsram) {
				ret = regulator_set_voltage(cl->vsram, next_vsram,
							    VSRAM_MAX_UV);
				if (ret)
					return ret;
				cur_vsram = next_vsram;
			}

			if (cur_vsram >= VSRAM_MAX_UV)
				next_vproc = target_vproc;
			else
				next_vproc = min(target_vproc,
						 cur_vsram - VSRAM_VPROC_DIFF_UV);

			if (next_vproc != cur_vproc) {
				ret = regulator_set_voltage(cl->vproc, next_vproc,
							    VPROC_MAX_UV);
				if (ret)
					return ret;
				cur_vproc = next_vproc;
			}

			usleep_range(PMIC_SETTLE_US, PMIC_SETTLE_US + 20);
			if (cur_vproc >= target_vproc && cur_vsram >= target_vsram)
				return 0;
		}
		return -ETIMEDOUT;
	} else {
		/* Ramp DOWN: always lower VPROC first, then VSRAM. */
		for (step = 0; step < 16; step++) {
			int next_vproc = max(cur_vsram - VSRAM_VPROC_STEP_UV,
					     target_vproc);
			int next_vsram;

			next_vproc = clamp(next_vproc, VPROC_MIN_UV, VPROC_MAX_UV);
			if (next_vproc != cur_vproc) {
				ret = regulator_set_voltage(cl->vproc, next_vproc,
							    VPROC_MAX_UV);
				if (ret)
					return ret;
				cur_vproc = next_vproc;
			}

			next_vsram = clamp(cur_vproc + VSRAM_VPROC_DIFF_UV,
					   VSRAM_MIN_UV, VSRAM_MAX_UV);
			if (next_vsram != cur_vsram) {
				ret = regulator_set_voltage(cl->vsram, next_vsram,
							    VSRAM_MAX_UV);
				if (ret)
					return ret;
				cur_vsram = next_vsram;
			}

			usleep_range(PMIC_SETTLE_US, PMIC_SETTLE_US + 20);
			if (cur_vproc <= target_vproc && cur_vsram <= target_vsram)
				return 0;
		}
		return -ETIMEDOUT;
	}
}

static struct mt6768_cluster *mt6768_cpu_to_cluster(unsigned int cpu)
{
	if (!g_cpufreq)
		return NULL;
	return cpu < 6 ? &g_cpufreq->clusters[0] : &g_cpufreq->clusters[1];
}

static unsigned int mt6768_cpufreq_get(unsigned int cpu)
{
	struct mt6768_cluster *cl = mt6768_cpu_to_cluster(cpu);

	if (!cl)
		return 0;
	if (READ_ONCE(cl->state_valid)) {
		unsigned int idx = READ_ONCE(cl->cur_idx);

		if (idx < cl->num_opps)
			return cl->opps[idx].freq_khz;
	}
	return mt6768_read_pll_khz(cl->pll_con1, cl->ckdiv1_cfg);
}

static int mt6768_cpufreq_target_index(struct cpufreq_policy *policy,
				       unsigned int index)
{
	struct mt6768_cluster *cl = policy->driver_data;
	struct mt6768_cpufreq_drv *drv;
	struct mt6768_cluster *ll;
	const struct mt6768_opp_entry *opp, *cci_opp;
	unsigned int new_ll_idx, new_l_idx, target_cci_idx;
	int cur_vproc12, target_vproc12;
	int cur_vproc11 = 0, target_vproc11 = 0;
	bool need_cl_pll, need_cci_pll;
	int ret = 0;

	if (!cl || !cl->drv || index >= cl->num_opps)
		return -EINVAL;

	drv = cl->drv;
	ll = &drv->clusters[0];
	opp = &cl->opps[index];

	mutex_lock(&drv->dvfs_lock);

	new_ll_idx = cl->is_big ?
		(ll->state_valid ? ll->cur_idx : ll->num_opps - 1) : index;
	new_l_idx = cl->is_big ? index :
		(drv->clusters[1].state_valid ? drv->clusters[1].cur_idx :
						drv->clusters[1].num_opps - 1);
	target_cci_idx = min_t(unsigned int, max(new_ll_idx, new_l_idx),
			       ARRAY_SIZE(mt6768_cci_opps) - 1);
	cci_opp = &ll->cci_opps[target_cci_idx];

	need_cl_pll = !cl->state_valid || cl->cur_idx != index;
	need_cci_pll = ll->has_cci && target_cci_idx != drv->cci_idx;
	if (!need_cl_pll && !need_cci_pll)
		goto out;

	/*
	 * CCI shares VPROC12/VSRAM12 with the Little cluster, so VPROC12 must
	 * always cover max(Little OPP voltage, CCI OPP voltage).
	 */
	target_vproc12 = max(ll->opps[new_ll_idx].volt_uv, cci_opp->volt_uv);
	cur_vproc12 = regulator_get_voltage(ll->vproc);
	if (cur_vproc12 < 0) {
		ret = cur_vproc12;
		goto out;
	}

	if (cl->is_big) {
		target_vproc11 = opp->volt_uv;
		cur_vproc11 = regulator_get_voltage(cl->vproc);
		if (cur_vproc11 < 0) {
			ret = cur_vproc11;
			goto out;
		}
	}

	/* Phase 1: Raise any supply rails before increasing any PLL frequency. */
	if (target_vproc12 > cur_vproc12) {
		ret = mt6768_set_volt_pair(ll, target_vproc12);
		if (ret) {
			WRITE_ONCE(ll->state_valid, false);
			goto out;
		}
	}
	if (cl->is_big && target_vproc11 > cur_vproc11) {
		ret = mt6768_set_volt_pair(cl, target_vproc11);
		if (ret) {
			WRITE_ONCE(cl->state_valid, false);
			goto out;
		}
	}

	/* Phase 2: Program target cluster PLL and coordinated CCIPLL. */
	if (need_cl_pll)
		mt6768_set_pll_rate(cl->pll_con1, cl->ckdiv1_cfg,
				    opp->freq_khz, opp->pos_div);
	if (need_cci_pll) {
		mt6768_set_pll_rate(ll->cci_con1, ll->cci_ckdiv1,
				    cci_opp->freq_khz, cci_opp->pos_div);
		drv->cci_idx = target_cci_idx;
	}
	WRITE_ONCE(cl->cur_idx, index);
	WRITE_ONCE(cl->state_valid, true);

	/*
	 * Phase 3: Lower supply rails only after PLLs are at final frequencies.
	 * If a voltage drop fails, the PLL is already safely running at a higher
	 * voltage, so warn and keep cur_idx/state_valid aligned with HW.
	 */
	if (cl->is_big && target_vproc11 < cur_vproc11) {
		int vret = mt6768_set_volt_pair(cl, target_vproc11);

		if (vret)
			dev_warn_ratelimited(drv->dev,
					     "%s: Phase 3 voltage drop failed: %d\n",
					     cl->name, vret);
	}
	if (target_vproc12 < cur_vproc12) {
		int vret = mt6768_set_volt_pair(ll, target_vproc12);

		if (vret)
			dev_warn_ratelimited(drv->dev,
					     "little/cci: Phase 3 voltage drop failed: %d\n",
					     vret);
	}

out:
	mutex_unlock(&drv->dvfs_lock);
	return ret;
}

static int mt6768_cpufreq_init(struct cpufreq_policy *policy)
{
	struct mt6768_cluster *cl = mt6768_cpu_to_cluster(policy->cpu);
	struct device *cpu_dev;
	unsigned int cpu, i;

	if (!cl)
		return -ENODEV;

	cpumask_clear(policy->cpus);
	if (policy->cpu < 6) {
		for (cpu = 0; cpu < 6; cpu++)
			if (cpu_possible(cpu))
				cpumask_set_cpu(cpu, policy->cpus);
	} else {
		for (cpu = 6; cpu < 8; cpu++)
			if (cpu_possible(cpu))
				cpumask_set_cpu(cpu, policy->cpus);
	}

	for_each_cpu(cpu, policy->cpus) {
		cpu_dev = get_cpu_device(cpu);
		if (!cpu_dev)
			continue;
		for (i = 0; i < cl->num_opps; i++) {
			int err = dev_pm_opp_add(cpu_dev,
						 (unsigned long)cl->opps[i].freq_khz * 1000UL,
						 cl->opps[i].volt_uv);
			if (err && err != -EEXIST)
				dev_warn(cpu_dev, "mt6768-cpufreq: opp %u kHz add failed: %d\n",
					 cl->opps[i].freq_khz, err);
		}
	}

	policy->driver_data = cl;
	policy->freq_table = cl->freq_table;
	policy->cpuinfo.transition_latency = 250000; /* 250 us */
	policy->dvfs_possible_from_any_cpu = true;

	return 0;
}

static void mt6768_cpufreq_register_em(struct cpufreq_policy *policy)
{
	struct device *cpu_dev = get_cpu_device(policy->cpu);

	if (cpu_dev)
		dev_pm_opp_of_register_em(cpu_dev, policy->cpus);
}

static struct cpufreq_driver mt6768_cpufreq_driver = {
	.name		= "mt6768-cpufreq",
	.flags		= CPUFREQ_NEED_INITIAL_FREQ_CHECK |
			  CPUFREQ_IS_COOLING_DEV,
	.verify		= cpufreq_generic_frequency_table_verify,
	.target_index	= mt6768_cpufreq_target_index,
	.get		= mt6768_cpufreq_get,
	.init		= mt6768_cpufreq_init,
	.register_em	= mt6768_cpufreq_register_em,
	.attr		= cpufreq_generic_attr,
};

static int mt6768_setup_cluster(struct device *dev, struct mt6768_cpufreq_drv *drv,
				struct mt6768_cluster *cl,
				const char *name, bool is_big,
				void __iomem *pll_con1, void __iomem *ckdiv1,
				void __iomem *cci_con1, void __iomem *cci_ckdiv1,
				const char *vproc_name, const char *vsram_name,
				const struct mt6768_opp_entry *opps,
				const struct mt6768_opp_entry *cci_opps,
				unsigned int num_opps)
{
	unsigned int i;

	cl->name = name;
	cl->drv = drv;
	cl->is_big = is_big;
	cl->pll_con1 = pll_con1;
	cl->ckdiv1_cfg = ckdiv1;
	cl->cci_con1 = cci_con1;
	cl->cci_ckdiv1 = cci_ckdiv1;
	cl->has_cci = (cci_con1 && cci_ckdiv1 && cci_opps);
	cl->opps = opps;
	cl->cci_opps = cci_opps;
	cl->num_opps = num_opps;
	cl->cur_idx = UINT_MAX;
	cl->state_valid = false;

	cl->vproc = devm_regulator_get(dev, vproc_name);
	if (IS_ERR(cl->vproc))
		return dev_err_probe(dev, PTR_ERR(cl->vproc),
				     "failed to get %s\n", vproc_name);

	cl->vsram = devm_regulator_get(dev, vsram_name);
	if (IS_ERR(cl->vsram))
		return dev_err_probe(dev, PTR_ERR(cl->vsram),
				     "failed to get %s\n", vsram_name);

	cl->freq_table = devm_kcalloc(dev, num_opps + 1,
				      sizeof(*cl->freq_table), GFP_KERNEL);
	if (!cl->freq_table)
		return -ENOMEM;

	for (i = 0; i < num_opps; i++) {
		cl->freq_table[i].driver_data = i;
		cl->freq_table[i].frequency = opps[i].freq_khz;
	}
	cl->freq_table[num_opps].frequency = CPUFREQ_TABLE_END;

	dev_info(dev, "%s init: freq=%u kHz vproc=%d uV vsram=%d uV con1=0x%08x ckdiv=0x%08x\n",
		 name,
		 mt6768_read_pll_khz(pll_con1, ckdiv1),
		 regulator_get_voltage(cl->vproc),
		 regulator_get_voltage(cl->vsram),
		 readl(pll_con1), readl(ckdiv1));
	if (cl->has_cci)
		dev_info(dev, "cci init: freq=%u kHz con1=0x%08x ckdiv=0x%08x\n",
			 mt6768_read_pll_khz(cci_con1, cci_ckdiv1),
			 readl(cci_con1), readl(cci_ckdiv1));

	return 0;
}

static int mt6768_cpufreq_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *apmixed_np, *mcucfg_np;
	struct mt6768_cpufreq_drv *drv;
	int ret;

	BUILD_BUG_ON(ARRAY_SIZE(mt6768_ll_opps) != ARRAY_SIZE(mt6768_cci_opps));
	BUILD_BUG_ON(ARRAY_SIZE(mt6768_l_opps) != ARRAY_SIZE(mt6768_cci_opps));

	drv = devm_kzalloc(dev, sizeof(*drv), GFP_KERNEL);
	if (!drv)
		return -ENOMEM;
	drv->dev = dev;
	mutex_init(&drv->dvfs_lock);
	drv->cci_idx = UINT_MAX;

	apmixed_np = of_find_compatible_node(NULL, NULL, "mediatek,apmixed");
	if (!apmixed_np)
		return -ENODEV;
	drv->apmixed_base = of_iomap(apmixed_np, 0);
	of_node_put(apmixed_np);
	if (!drv->apmixed_base)
		return -ENOMEM;

	mcucfg_np = of_find_compatible_node(NULL, NULL, "mediatek,mcucfg");
	if (!mcucfg_np) {
		ret = -ENODEV;
		goto err_unmap_apmixed;
	}
	drv->mcucfg_base = of_iomap(mcucfg_np, 0);
	of_node_put(mcucfg_np);
	if (!drv->mcucfg_base) {
		ret = -ENOMEM;
		goto err_unmap_apmixed;
	}

	ret = mt6768_setup_cluster(dev, drv, &drv->clusters[0], "little", false,
				   drv->apmixed_base + ARMPLL_LL_CON1_OFS,
				   drv->mcucfg_base + CKDIV1_LL_CFG_OFS,
				   drv->apmixed_base + CCIPLL_CON1_OFS,
				   drv->mcucfg_base + CKDIV1_CCI_CFG_OFS,
				   "vproc12", "vsram-proc12",
				   mt6768_ll_opps, mt6768_cci_opps,
				   ARRAY_SIZE(mt6768_ll_opps));
	if (ret)
		goto err_unmap_mcucfg;

	ret = mt6768_setup_cluster(dev, drv, &drv->clusters[1], "big", true,
				   drv->apmixed_base + ARMPLL_L_CON1_OFS,
				   drv->mcucfg_base + CKDIV1_L_CFG_OFS,
				   NULL, NULL,
				   "vproc11", "vsram-proc11",
				   mt6768_l_opps, NULL,
				   ARRAY_SIZE(mt6768_l_opps));
	if (ret)
		goto err_unmap_mcucfg;

	if (g_cpufreq) {
		dev_info(dev, "mt6768-cpufreq already registered, skipping duplicate node\n");
		ret = -EBUSY;
		goto err_unmap_mcucfg;
	}

	g_cpufreq = drv;
	platform_set_drvdata(pdev, drv);

	ret = cpufreq_register_driver(&mt6768_cpufreq_driver);
	if (ret) {
		dev_err(dev, "cpufreq_register_driver failed: %d\n", ret);
		g_cpufreq = NULL;
		goto err_unmap_mcucfg;
	}

	dev_info(dev, "MT6768 CPUfreq DVFS active (LL 500..1800 MHz, L 850..2000 MHz, coordinated CCI 500..1277 MHz)\n");
	return 0;

err_unmap_mcucfg:
	iounmap(drv->mcucfg_base);
err_unmap_apmixed:
	iounmap(drv->apmixed_base);
	return ret;
}

static const struct of_device_id mt6768_cpufreq_of_match[] = {
	{ .compatible = "mediatek,mt-cpufreq" },
	{ }
};

static struct platform_driver mt6768_cpufreq_platdrv = {
	.probe = mt6768_cpufreq_probe,
	.driver = {
		.name = "mt6768-cpufreq",
		.of_match_table = mt6768_cpufreq_of_match,
		.suppress_bind_attrs = true,
	},
};
static int __init mt6768_cpufreq_platdrv_init(void)
{
	return platform_driver_register(&mt6768_cpufreq_platdrv);
}
late_initcall(mt6768_cpufreq_platdrv_init);
