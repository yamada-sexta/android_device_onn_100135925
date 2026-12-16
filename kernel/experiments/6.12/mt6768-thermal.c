// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6768/MT8786 AUXADC Thermal Controller driver for Linux 6.12 on onn 100135925 (t402aa).
 *
 * Uses the exact stock MT6768 thermal controller (0x1100b000), AUXADC CH11 (0x11001000),
 * APMIXEDSYS TS_CON0/1 (0x1000c600), INFRACFG_AO reset (0x10001120/124), and LK
 * /chosen atag,devinfo factory calibration words (indices 101, 100, 102, 114).
 *
 * Exposes 4 logical OF thermal sensors (#thermal-sensor-cells = <1>):
 *   0: CPU Big   (max of TS_MCU7, TS_MCU8)
 *   1: CPU Little (max of TS_MCU4, TS_MCU5, TS_MCU6)
 *   2: GPU       (TS_MCU2)
 *   3: SoC Max   (max of TS_MCU2..TS_MCU8)
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/jiffies.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/thermal.h>

#define MT6768_THERM_PHYS	0x1100b000u
#define MT6768_AUXADC_PHYS	0x11001000u
#define MT6768_INFRA_PHYS	0x10001000u
#define MT6768_APMIXED_PHYS	0x1000c000u

/* INFRACFG_AO reset registers for thermal controller (bit 0) */
#define INFRA_GLOBALCON_RST0_SET	0x120
#define INFRA_GLOBALCON_RST0_CLR	0x124

/* APMIXEDSYS thermal sensor buffer/mux registers */
#define APMIXED_TS_CON0			0x600
#define APMIXED_TS_CON1			0x604
#define TS_CON0_TURN_OFF		0x30000000u

/* AUXADC registers */
#define AUXADC_CON0			0x000
#define AUXADC_CON1_SET			0x008
#define AUXADC_CON1_CLR			0x00c
#define AUXADC_DAT11			0x040

/* Per-TC thermal controller registers (base + tc_offset) */
#define TEMPMONCTL0			0x000
#define TEMPMONCTL1			0x004
#define TEMPMONCTL2			0x008
#define TEMPMONINT			0x00c
#define TEMPMONINTSTS			0x010
#define TEMPMONIDET0			0x014
#define TEMPMONIDET1			0x018
#define TEMPMONIDET2			0x01c
#define TEMPMSRCTL0			0x038
#define TEMPMSRCTL1			0x03c
#define TEMPAHBPOLL			0x040
#define TEMPAHBTO			0x044
#define TEMPADCPNP0			0x048
#define TEMPADCPNP1			0x04c
#define TEMPADCPNP2			0x050
#define TEMPADCMUX			0x054
#define TEMPADCEN			0x060
#define TEMPPNPMUXADDR			0x064
#define TEMPADCMUXADDR			0x068
#define TEMPADCENADDR			0x074
#define TEMPADCVALIDADDR		0x078
#define TEMPADCVOLTADDR			0x07c
#define TEMPRDCTRL			0x080
#define TEMPADCVALIDMASK		0x084
#define TEMPADCVOLTAGESHIFT		0x088
#define TEMPADCWRITECTRL		0x08c
#define TEMPMSR0			0x090
#define TEMPMSR1			0x094
#define TEMPMSR2			0x098
#define TEMPADCPNP3			0x0b4
#define TEMPMSR3			0x0b8

/* Shared thermal controller status/spare registers */
#define THAHBST0			0xf18
#define PTPSPARE0			0xf20
#define PTPSPARE1			0xf24
#define PTPSPARE2			0xf28

#define THERMAL_INIT_VALUE		0xda1u

/* /chosen atag,devinfo calibration word indices (stock MT6768 mtk_tc.c) */
#define DEVINFO_IDX_TEMP0		101
#define DEVINFO_IDX_TEMP1		100
#define DEVINFO_IDX_TEMP2		102
#define DEVINFO_IDX_TEMP3		114
#define DEVINFO_MIN_SIZE		115

enum mt6768_ts_id {
	TS_MCU1 = 0,
	TS_MCU2,
	TS_MCU3,
	TS_MCU4,
	TS_MCU5,
	TS_MCU6,
	TS_MCU7,
	TS_MCU8,
	TS_MCU_NUM,
};

enum mt6768_tz_id {
	MT6768_TZ_CPU_BIG = 0,
	MT6768_TZ_CPU_LITTLE,
	MT6768_TZ_GPU,
	MT6768_TZ_SOC_MAX,
	MT6768_TZ_NUM,
};

struct mt6768_tc_cfg {
	u32 offset;
	u8 ts_count;
	u8 ts[3];
};

static const struct mt6768_tc_cfg mt6768_tcs[3] = {
	{ .offset = 0x000, .ts_count = 3, .ts = { TS_MCU1, TS_MCU2, TS_MCU3 } },
	{ .offset = 0x100, .ts_count = 3, .ts = { TS_MCU4, TS_MCU5, TS_MCU6 } },
	{ .offset = 0x200, .ts_count = 2, .ts = { TS_MCU7, TS_MCU8, 0 } },
};

struct mt6768_thermal;

struct mt6768_thermal_zone {
	struct mt6768_thermal *mt;
	enum mt6768_tz_id id;
	struct thermal_zone_device *tzd;
};

struct mt6768_thermal {
	struct device *dev;
	void __iomem *therm_base;
	void __iomem *auxadc_base;
	void __iomem *infra_base;
	void __iomem *apmixed_base;
	struct clk *clk_therm;
	struct clk *clk_auxadc;
	struct mutex lock;

	/* Calibration parameters (matching stock MT6768 mtk_tc.c) */
	s32 degc_cali;
	s32 o_slope;
	s32 o_slope_sign;
	s32 oe;
	s32 gain;
	s32 x_roomt[TS_MCU_NUM];
	int last_temp_mc[TS_MCU_NUM];
	unsigned int err_count[TS_MCU_NUM];
	unsigned long ready_jiffies;
	bool hw_active;

	struct mt6768_thermal_zone zones[MT6768_TZ_NUM];
};

struct mt6768_devinfo_tag {
	u32 data_size;
	u32 data[];
};

static void mt6768_thermal_load_calibration(struct mt6768_thermal *mt)
{
	struct device_node *chosen;
	const struct mt6768_devinfo_tag *tag;
	int prop_len = 0;
	u32 temp0 = 0, temp1 = 0, temp2 = 0, temp3 = 0;
	s32 adc_ge = 512, adc_oe = 512;
	s32 degc_cali = 40, cali_en = 0, o_slope = 0, o_slope_sign = 0, gid = 0;
	s32 vts[TS_MCU_NUM] = { 260, 260, 260, 260, 260, 260, 260, 260 };
	s32 ge;
	int i;

	chosen = of_find_node_by_path("/chosen");
	if (chosen) {
		tag = of_get_property(chosen, "atag,devinfo", &prop_len);
		if (tag && prop_len >= (int)(sizeof(u32) * (1 + DEVINFO_MIN_SIZE)) &&
		    tag->data_size >= DEVINFO_MIN_SIZE) {
			temp0 = tag->data[DEVINFO_IDX_TEMP0];
			temp1 = tag->data[DEVINFO_IDX_TEMP1];
			temp2 = tag->data[DEVINFO_IDX_TEMP2];
			temp3 = tag->data[DEVINFO_IDX_TEMP3];

			adc_ge = (temp0 >> 22) & 0x3ff;
			adc_oe = (temp0 >> 12) & 0x3ff;
			vts[TS_MCU1] = (temp1 >> 17) & 0x1ff;
			vts[TS_MCU2] = (temp1 >> 8) & 0x1ff;
			vts[TS_MCU3] = temp0 & 0x1ff;
			vts[TS_MCU4] = (temp2 >> 23) & 0x1ff;
			vts[TS_MCU5] = (temp2 >> 5) & 0x1ff;
			vts[TS_MCU6] = temp3 & 0x1ff;
			vts[TS_MCU7] = (temp3 >> 9) & 0x1ff;
			vts[TS_MCU8] = (temp3 >> 18) & 0x1ff;
			degc_cali = (temp1 >> 1) & 0x3f;
			cali_en = temp1 & 0x1;
			o_slope_sign = (temp1 >> 7) & 0x1;
			o_slope = (temp1 >> 26) & 0x3f;
			gid = (temp0 >> 9) & 0x1;
			if (!gid)
				o_slope = 0;
		}
		of_node_put(chosen);
	}

	if (cali_en == 1) {
		if (adc_ge < 265 || adc_ge > 758)
			adc_ge = 512;
		if (adc_oe < 265 || adc_oe > 758)
			adc_oe = 512;
		for (i = 0; i < TS_MCU_NUM; i++) {
			if (vts[i] < -8 || vts[i] > 484)
				vts[i] = 260;
		}
		if (degc_cali < 1 || degc_cali > 63)
			degc_cali = 40;
	} else {
		dev_warn(mt->dev, "thermal efuse not calibrated, using defaults\n");
		adc_ge = 512;
		adc_oe = 512;
		for (i = 0; i < TS_MCU_NUM; i++)
			vts[i] = 260;
		degc_cali = 40;
		o_slope_sign = 0;
		o_slope = 0;
	}

	ge = ((adc_ge - 512) * 10000) / 4096;
	mt->oe = adc_oe - 512;
	mt->gain = 10000 + ge;
	mt->degc_cali = degc_cali;
	mt->o_slope = o_slope;
	mt->o_slope_sign = o_slope_sign;

	for (i = 0; i < TS_MCU_NUM; i++) {
		s32 fmt = vts[i] + 3350 - mt->oe;

		mt->x_roomt[i] = (((fmt * 10000) / 4096) * 10000) / mt->gain;
		mt->last_temp_mc[i] = 35000;
	}

	dev_info(mt->dev, "mt6768 thermal cal: en=%d degc=%d.%dC gain=%d oe=%d slope=%c%d\n",
		 cali_en, degc_cali / 2, (degc_cali & 1) ? 5 : 0,
		 mt->gain, mt->oe, o_slope_sign ? '-' : '+', o_slope);
}

static int mt6768_raw_to_mc(struct mt6768_thermal *mt, u32 raw, int ts)
{
	s32 f1, f2, f3, f4, denom;

	if (raw == 0 || raw >= 0xfff)
		return mt->last_temp_mc[ts];

	f1 = (mt->degc_cali * 10) >> 1;
	f2 = (s32)raw - mt->oe;
	f3 = (((((f2 * 10000) >> 12) * 10000) / mt->gain) - mt->x_roomt[ts]);
	f3 = (f3 * 15) / 18;

	denom = mt->o_slope_sign ? (1534 - mt->o_slope * 10) : (1534 + mt->o_slope * 10);
	if (denom <= 0)
		denom = 1534;

	f4 = (f3 * 1000) / denom;
	f4 = -f4;

	return (f1 + f4) * 100;
}

static void mt6768_thermal_fast_init_tc(struct mt6768_thermal *mt, u32 off)
{
	u32 val;
	int cnt;

	writel(0x00001000u + THERMAL_INIT_VALUE, mt->therm_base + PTPSPARE2);
	writel(1, mt->therm_base + off + TEMPMONCTL1);
	writel(1, mt->therm_base + off + TEMPMONCTL2);
	writel(1, mt->therm_base + off + TEMPAHBPOLL);
	writel(0x000000ffu, mt->therm_base + off + TEMPAHBTO);
	writel(0, mt->therm_base + off + TEMPMONIDET0);
	writel(0, mt->therm_base + off + TEMPMONIDET1);
	writel(0, mt->therm_base + off + TEMPMSRCTL0);

	writel(0x1, mt->therm_base + off + TEMPADCPNP0);
	writel(0x2, mt->therm_base + off + TEMPADCPNP1);
	writel(0x3, mt->therm_base + off + TEMPADCPNP2);
	writel(0x4, mt->therm_base + off + TEMPADCPNP3);

	writel(MT6768_THERM_PHYS + PTPSPARE0, mt->therm_base + off + TEMPPNPMUXADDR);
	writel(MT6768_THERM_PHYS + PTPSPARE0, mt->therm_base + off + TEMPADCMUXADDR);
	writel(MT6768_THERM_PHYS + PTPSPARE1, mt->therm_base + off + TEMPADCENADDR);
	writel(MT6768_THERM_PHYS + PTPSPARE2, mt->therm_base + off + TEMPADCVALIDADDR);
	writel(MT6768_THERM_PHYS + PTPSPARE2, mt->therm_base + off + TEMPADCVOLTADDR);
	writel(0x0, mt->therm_base + off + TEMPRDCTRL);
	writel(0x0000002cu, mt->therm_base + off + TEMPADCVALIDMASK);
	writel(0x0, mt->therm_base + off + TEMPADCVOLTAGESHIFT);
	writel(0x3, mt->therm_base + off + TEMPADCWRITECTRL);
	writel(0x0, mt->therm_base + off + TEMPMONINT);
	writel(0xf, mt->therm_base + off + TEMPMONCTL0);

	for (cnt = 0; cnt < 20; cnt++) {
		val = readl(mt->therm_base + off + TEMPMSR0) & 0x0fffu;
		if (val == THERMAL_INIT_VALUE)
			break;
		udelay(2);
	}
	for (cnt = 0; cnt < 20; cnt++) {
		val = readl(mt->therm_base + off + TEMPMSR1) & 0x0fffu;
		if (val == THERMAL_INIT_VALUE)
			break;
		udelay(2);
	}
	for (cnt = 0; cnt < 20; cnt++) {
		val = readl(mt->therm_base + off + TEMPMSR2) & 0x0fffu;
		if (val == THERMAL_INIT_VALUE)
			break;
		udelay(2);
	}
	for (cnt = 0; cnt < 20; cnt++) {
		val = readl(mt->therm_base + off + TEMPMSR3) & 0x0fffu;
		if (val == THERMAL_INIT_VALUE)
			break;
		udelay(2);
	}
}

static void mt6768_thermal_hw_init(struct mt6768_thermal *mt)
{
	u32 val;
	int i, j, cnt;

	/* 1. Reset thermal controller via INFRACFG_AO bit 0 (write-1-to-set/clear) */
	writel(0x1u, mt->infra_base + INFRA_GLOBALCON_RST0_SET);
	udelay(10);
	writel(0x1u, mt->infra_base + INFRA_GLOBALCON_RST0_CLR);
	udelay(10);

	/* 2. Turn ON thermal sensor buffer: TS_CON0[29:28] = 2'b00 */
	val = readl(mt->apmixed_base + APMIXED_TS_CON0);
	val &= ~TS_CON0_TURN_OFF;
	writel(val, mt->apmixed_base + APMIXED_TS_CON0);
	udelay(200);

	/* 3. Fast-init workaround across all 3 TCs */
	for (i = 0; i < ARRAY_SIZE(mt6768_tcs); i++)
		mt6768_thermal_fast_init_tc(mt, mt6768_tcs[i].offset);

	for (cnt = 0; cnt < 50; cnt++) {
		if ((readl(mt->therm_base + THAHBST0) >> 16) == 0)
			break;
		udelay(5);
	}

	/* Pause and disable all periodic sensing points before normal config */
	for (i = 0; i < ARRAY_SIZE(mt6768_tcs); i++) {
		u32 off = mt6768_tcs[i].offset;

		val = readl(mt->therm_base + off + TEMPMSRCTL1);
		writel(val | 0x10eu, mt->therm_base + off + TEMPMSRCTL1);
		writel(0x0, mt->therm_base + off + TEMPMONCTL0);
	}

	/* 4. Configure AUXADC channel 11 for thermal controller polling */
	val = readl(mt->auxadc_base + AUXADC_CON0);
	val &= ~0x800u;
	writel(val, mt->auxadc_base + AUXADC_CON0);
	writel(0x800u, mt->auxadc_base + AUXADC_CON1_CLR);

	/* 5. Configure TC0/TC1/TC2 normal periodic measurement */
	for (i = 0; i < ARRAY_SIZE(mt6768_tcs); i++) {
		u32 off = mt6768_tcs[i].offset;

		writel(0x0000000cu, mt->therm_base + off + TEMPMONCTL1);
		writel(0x0001003bu, mt->therm_base + off + TEMPMONCTL2);
		writel(0x0000030du, mt->therm_base + off + TEMPAHBPOLL);
		writel(0x00000492u, mt->therm_base + off + TEMPMSRCTL0); /* 2-of-4 filter */
		writel(0xffffffffu, mt->therm_base + off + TEMPAHBTO);
		writel(0x0, mt->therm_base + off + TEMPMONIDET0);
		writel(0x0, mt->therm_base + off + TEMPMONIDET1);
		writel(0x0, mt->therm_base + off + TEMPMONIDET2);

		writel(0x800u, mt->therm_base + off + TEMPADCMUX);
		writel(MT6768_AUXADC_PHYS + AUXADC_CON1_CLR,
		       mt->therm_base + off + TEMPADCMUXADDR);
		writel(0x800u, mt->therm_base + off + TEMPADCEN);
		writel(MT6768_AUXADC_PHYS + AUXADC_CON1_SET,
		       mt->therm_base + off + TEMPADCENADDR);
		writel(MT6768_AUXADC_PHYS + AUXADC_DAT11,
		       mt->therm_base + off + TEMPADCVALIDADDR);
		writel(MT6768_AUXADC_PHYS + AUXADC_DAT11,
		       mt->therm_base + off + TEMPADCVOLTADDR);
		writel(0x0, mt->therm_base + off + TEMPRDCTRL);
		writel(0x0000002cu, mt->therm_base + off + TEMPADCVALIDMASK);
		writel(0x0, mt->therm_base + off + TEMPADCVOLTAGESHIFT);

		for (j = 0; j < mt6768_tcs[i].ts_count; j++) {
			u32 pnp_reg = off + TEMPADCPNP0 + (j * 4);
			u32 mux_val = mt6768_tcs[i].ts[j] & 0x7u;

			writel(mux_val, mt->therm_base + pnp_reg);
		}

		writel(MT6768_APMIXED_PHYS + APMIXED_TS_CON1,
		       mt->therm_base + off + TEMPPNPMUXADDR);
		writel(0x3u, mt->therm_base + off + TEMPADCWRITECTRL);
		writel(0x0, mt->therm_base + off + TEMPMONINT);
	}

	writel(0x800u, mt->auxadc_base + AUXADC_CON1_SET);

	/* Enable periodic sensing points and release pause */
	for (i = 0; i < ARRAY_SIZE(mt6768_tcs); i++) {
		u32 off = mt6768_tcs[i].offset;
		u32 mask = (1u << mt6768_tcs[i].ts_count) - 1u;

		writel(mask, mt->therm_base + off + TEMPMONCTL0);
		val = readl(mt->therm_base + off + TEMPMSRCTL1);
		writel(val & ~0x10eu, mt->therm_base + off + TEMPMSRCTL1);
	}

	memset(mt->err_count, 0, sizeof(mt->err_count));
	mt->ready_jiffies = jiffies + msecs_to_jiffies(25);
}

static void mt6768_thermal_hw_stop(struct mt6768_thermal *mt)
{
	u32 val;
	int i;

	for (i = 0; i < ARRAY_SIZE(mt6768_tcs); i++)
		writel(0x0, mt->therm_base + mt6768_tcs[i].offset + TEMPMONCTL0);

	val = readl(mt->apmixed_base + APMIXED_TS_CON0);
	writel(val | TS_CON0_TURN_OFF, mt->apmixed_base + APMIXED_TS_CON0);
}

#define MT6768_THERMAL_MAX_STALE	5

static bool mt6768_tz_uses_ts(enum mt6768_tz_id tz_id, u8 ts)
{
	switch (tz_id) {
	case MT6768_TZ_CPU_BIG:
		return ts == TS_MCU7 || ts == TS_MCU8;
	case MT6768_TZ_CPU_LITTLE:
		return ts >= TS_MCU4 && ts <= TS_MCU6;
	case MT6768_TZ_GPU:
		return ts == TS_MCU2;
	case MT6768_TZ_SOC_MAX:
	default:
		return ts >= TS_MCU2 && ts <= TS_MCU8;
	}
}

static int mt6768_read_sensor_mc(struct mt6768_thermal *mt, int tc_idx, int order,
				 bool count_stale, bool *stale)
{
	u32 off = mt6768_tcs[tc_idx].offset;
	u8 ts = mt6768_tcs[tc_idx].ts[order];
	u32 raw = readl(mt->therm_base + off + TEMPMSR0 + (order * 4)) & 0x0fffu;
	int mc;

	/* Ignore transient sentinel values during post-init conversion grace window */
	if (raw == 0 || raw == THERMAL_INIT_VALUE || raw >= 0xfff) {
		if (count_stale && time_after_eq(jiffies, mt->ready_jiffies)) {
			if (++mt->err_count[ts] >= MT6768_THERMAL_MAX_STALE)
				*stale = true;
		}
		return mt->last_temp_mc[ts];
	}

	mc = mt6768_raw_to_mc(mt, raw, ts);
	if (mc < -20000 || mc > 140000) {
		if (count_stale && time_after_eq(jiffies, mt->ready_jiffies)) {
			if (++mt->err_count[ts] >= MT6768_THERMAL_MAX_STALE)
				*stale = true;
		}
		return mt->last_temp_mc[ts];
	}

	mt->err_count[ts] = 0;
	mt->last_temp_mc[ts] = mc;
	return mc;
}

static int mt6768_thermal_get_temp(struct thermal_zone_device *tzd, int *temp)
{
	struct mt6768_thermal_zone *tz = thermal_zone_device_priv(tzd);
	struct mt6768_thermal *mt = tz->mt;
	int t[TS_MCU_NUM];
	bool stale = false;
	int i, j, res;

	mutex_lock(&mt->lock);
	if (!mt->hw_active) {
		mutex_unlock(&mt->lock);
		return -EAGAIN;
	}
	for (i = 0; i < ARRAY_SIZE(mt6768_tcs); i++) {
		for (j = 0; j < mt6768_tcs[i].ts_count; j++) {
			u8 ts = mt6768_tcs[i].ts[j];
			bool relevant = mt6768_tz_uses_ts(tz->id, ts);

			if (!relevant)
				continue;
			t[ts] = mt6768_read_sensor_mc(mt, i, j, true, &stale);
		}
	}
	if (stale) {
		dev_warn_ratelimited(mt->dev, "mt6768 thermal sensor stuck; reinitializing controller\n");
		mt6768_thermal_hw_init(mt);
	}
	mutex_unlock(&mt->lock);

	if (stale)
		return -EIO;

	switch (tz->id) {
	case MT6768_TZ_CPU_BIG:
		res = max(t[TS_MCU7], t[TS_MCU8]);
		break;
	case MT6768_TZ_CPU_LITTLE:
		res = max3(t[TS_MCU4], t[TS_MCU5], t[TS_MCU6]);
		break;
	case MT6768_TZ_GPU:
		res = t[TS_MCU2];
		break;
	case MT6768_TZ_SOC_MAX:
	default:
		res = t[TS_MCU2];
		for (i = TS_MCU3; i <= TS_MCU8; i++)
			res = max(res, t[i]);
		break;
	}

	*temp = res;
	return 0;
}

static const struct thermal_zone_device_ops mt6768_thermal_ops = {
	.get_temp = mt6768_thermal_get_temp,
};

static void mt6768_clk_disable_action(void *data)
{
	clk_disable_unprepare(data);
}

static int mt6768_thermal_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mt6768_thermal *mt;
	int i, ret, big_mc = 0, lit_mc = 0, gpu_mc = 0;

	mt = devm_kzalloc(dev, sizeof(*mt), GFP_KERNEL);
	if (!mt)
		return -ENOMEM;

	mt->dev = dev;
	mutex_init(&mt->lock);
	platform_set_drvdata(pdev, mt);

	mt->clk_therm = devm_clk_get(dev, "therm-main");
	if (IS_ERR(mt->clk_therm))
		return dev_err_probe(dev, PTR_ERR(mt->clk_therm),
				     "failed to get therm-main clk\n");

	mt->clk_auxadc = devm_clk_get(dev, "auxadc-main");
	if (IS_ERR(mt->clk_auxadc))
		return dev_err_probe(dev, PTR_ERR(mt->clk_auxadc),
				     "failed to get auxadc-main clk\n");

	mt->therm_base = devm_ioremap(dev, MT6768_THERM_PHYS, 0x1000);
	mt->auxadc_base = devm_ioremap(dev, MT6768_AUXADC_PHYS, 0x1000);
	mt->infra_base = devm_ioremap(dev, MT6768_INFRA_PHYS, 0x1000);
	mt->apmixed_base = devm_ioremap(dev, MT6768_APMIXED_PHYS, 0x1000);
	if (!mt->therm_base || !mt->auxadc_base || !mt->infra_base || !mt->apmixed_base)
		return -ENOMEM;

	ret = clk_prepare_enable(mt->clk_auxadc);
	if (ret)
		return ret;
	ret = devm_add_action_or_reset(dev, mt6768_clk_disable_action, mt->clk_auxadc);
	if (ret)
		return ret;
	ret = clk_prepare_enable(mt->clk_therm);
	if (ret)
		return ret;
	ret = devm_add_action_or_reset(dev, mt6768_clk_disable_action, mt->clk_therm);
	if (ret)
		return ret;

	mt6768_thermal_load_calibration(mt);
	mt6768_thermal_hw_init(mt);
	mt->hw_active = true;

	/* Allow one full TC polling cycle (~5 ms) so initial readings are real */
	msleep(15);

	for (i = 0; i < MT6768_TZ_NUM; i++) {
		mt->zones[i].mt = mt;
		mt->zones[i].id = i;
		mt->zones[i].tzd = devm_thermal_of_zone_register(dev, i,
								 &mt->zones[i],
								 &mt6768_thermal_ops);
		if (IS_ERR(mt->zones[i].tzd)) {
			dev_warn(dev, "thermal zone %d register returned %ld\n",
				 i, PTR_ERR(mt->zones[i].tzd));
			mt->zones[i].tzd = NULL;
		}
	}

	if (mt->zones[MT6768_TZ_CPU_BIG].tzd)
		mt6768_thermal_get_temp(mt->zones[MT6768_TZ_CPU_BIG].tzd, &big_mc);
	if (mt->zones[MT6768_TZ_CPU_LITTLE].tzd)
		mt6768_thermal_get_temp(mt->zones[MT6768_TZ_CPU_LITTLE].tzd, &lit_mc);
	if (mt->zones[MT6768_TZ_GPU].tzd)
		mt6768_thermal_get_temp(mt->zones[MT6768_TZ_GPU].tzd, &gpu_mc);

	dev_info(dev, "mt6768 thermal active: cpu-big=%d.%dC cpu-little=%d.%dC gpu=%d.%dC\n",
		 big_mc / 1000, abs(big_mc % 1000) / 100,
		 lit_mc / 1000, abs(lit_mc % 1000) / 100,
		 gpu_mc / 1000, abs(gpu_mc % 1000) / 100);
	return 0;
}

static int __maybe_unused mt6768_thermal_suspend(struct device *dev)
{
	struct mt6768_thermal *mt = dev_get_drvdata(dev);

	mutex_lock(&mt->lock);
	mt->hw_active = false;
	mt6768_thermal_hw_stop(mt);
	clk_disable_unprepare(mt->clk_therm);
	clk_disable_unprepare(mt->clk_auxadc);
	mutex_unlock(&mt->lock);
	return 0;
}

static int __maybe_unused mt6768_thermal_resume(struct device *dev)
{
	struct mt6768_thermal *mt = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&mt->lock);
	ret = clk_prepare_enable(mt->clk_auxadc);
	if (ret) {
		mutex_unlock(&mt->lock);
		return ret;
	}
	ret = clk_prepare_enable(mt->clk_therm);
	if (ret) {
		clk_disable_unprepare(mt->clk_auxadc);
		mutex_unlock(&mt->lock);
		return ret;
	}
	mt6768_thermal_hw_init(mt);
	mt->hw_active = true;
	mutex_unlock(&mt->lock);
	return 0;
}

static SIMPLE_DEV_PM_OPS(mt6768_thermal_pm_ops,
			 mt6768_thermal_suspend, mt6768_thermal_resume);

static const struct of_device_id mt6768_thermal_of_match[] = {
	{ .compatible = "mediatek,mt6768-thermal" },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6768_thermal_of_match);

static struct platform_driver mt6768_thermal_driver = {
	.probe = mt6768_thermal_probe,
	.driver = {
		.name = "mt6768-thermal",
		.of_match_table = mt6768_thermal_of_match,
		.pm = &mt6768_thermal_pm_ops,
	},
};

static int __init mt6768_thermal_init(void)
{
	return platform_driver_register(&mt6768_thermal_driver);
}
late_initcall(mt6768_thermal_init);
