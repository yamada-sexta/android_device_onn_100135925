// SPDX-License-Identifier: GPL-2.0
/*
 * Panel driver for onn 100135925 (t402aa): jd9366tc_hd_dsi_vdo_jadard_innolux_t402aa
 * Reconstructed from verified stock kernel parameters and DSI tables.
 */

#include <linux/string.h>
#include <linux/kernel.h>
#include "lcm_drv.h"
#include "disp_dts_gpio.h"

#define FRAME_WIDTH  (800)
#define FRAME_HEIGHT (1280)

#define REGFLAG_DELAY        0xFFFC
#define REGFLAG_UDELAY       0xFFFB
#define REGFLAG_END_OF_TABLE 0xFFFD

static struct LCM_UTIL_FUNCS lcm_util;

#define SET_RESET_PIN(v)       (lcm_util.set_reset_pin((v)))
#define MDELAY(n)              (lcm_util.mdelay(n))
#define UDELAY(n)              (lcm_util.udelay(n))
#define dsi_set_cmdq_V22(cmdq, cmd, count, ppara, force_update) \
	lcm_util.dsi_set_cmdq_V22(cmdq, cmd, count, ppara, force_update)
#define dsi_set_cmdq_V2(cmd, count, ppara, force_update) \
	lcm_util.dsi_set_cmdq_V2(cmd, count, ppara, force_update)
#define dsi_set_cmdq(pdata, queue_size, force_update) \
	lcm_util.dsi_set_cmdq(pdata, queue_size, force_update)
#define read_reg_v2(cmd, buffer, buffer_size) \
	lcm_util.dsi_dcs_read_lcm_reg_v2(cmd, buffer, buffer_size)

struct LCM_setting_table {
	unsigned int cmd;
	unsigned char count;
	unsigned char para_list[64];
};

static struct LCM_setting_table init_setting_vdo[] = {
	{0x30, 1, {0x01}},
	{0x78, 4, {0x49, 0x61, 0x02, 0x00}},
	{0x30, 1, {0x02}},
	{0x31, 1, {0x22}},
	{0x32, 1, {0x0c}},
	{0x33, 1, {0x30}},
	{0x3d, 1, {0x42}},
	{0x3f, 1, {0x61}},
	{0x42, 1, {0x82}},
	{0x44, 1, {0x21}},
	{0x49, 1, {0xc2}},
	{0x4a, 1, {0x3f}},
	{0x41, 12, {0x0c, 0x0c, 0x1c, 0x1c, 0x0c, 0x0c, 0x1c, 0x1c, 0x0c, 0x0c, 0x00, 0x00}},
	{0x5a, 11, {0x23, 0x23, 0x1c, 0x18, 0x20, 0x21, 0x12, 0x10, 0x0e, 0x0c, 0x0a}},
	{0x5b, 11, {0x08, 0x00, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23}},
	{0x5c, 11, {0x23, 0x23, 0x1d, 0x19, 0x20, 0x21, 0x13, 0x11, 0x0f, 0x0d, 0x0b}},
	{0x5d, 11, {0x09, 0x01, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23}},
	{0x5e, 11, {0x23, 0x23, 0x1d, 0x01, 0x20, 0x21, 0x11, 0x13, 0x09, 0x0b, 0x0d}},
	{0x5f, 11, {0x0f, 0x19, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23}},
	{0x60, 11, {0x23, 0x23, 0x1c, 0x00, 0x20, 0x21, 0x10, 0x12, 0x08, 0x0a, 0x0c}},
	{0x61, 11, {0x0e, 0x18, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23, 0x23}},
	{0x68, 1, {0x80}},
	{0x4e, 2, {0x05, 0x05}},
	{0x50, 2, {0x01, 0x01}},
	{0x55, 2, {0xfa, 0xfa}},
	{0x56, 2, {0xfa, 0xfa}},
	{0x6f, 3, {0x20, 0x00, 0x00}},
	{0x70, 3, {0x20, 0x00, 0x00}},
	{0x71, 3, {0xff, 0xff, 0x3f}},
	{0x72, 3, {0xff, 0xff, 0x3f}},
	{0x30, 1, {0x05}},
	{0x31, 1, {0x00}},
	{0x40, 3, {0x6f, 0x39, 0x39}},
	{0x30, 1, {0x07}},
	{0x31, 1, {0xc0}},
	{0x30, 1, {0x08}},
	{0x33, 1, {0x05}},
	{0x47, 1, {0x0a}},
	{0x48, 1, {0x0c}},
	{0x50, 1, {0x0d}},
	{0x5a, 1, {0x20}},
	{0x5b, 1, {0x00}},
	{0x5c, 1, {0x53}},
	{0x62, 1, {0x04}},
	{0x65, 1, {0x5f}},
	{0x5e, 1, {0x00}},
	{0x73, 1, {0x01}},
	{0x30, 1, {0x0a}},
	{0x33, 1, {0x00}},
	{0x3f, 1, {0x50}},
	{0x42, 1, {0x31}},
	{0x43, 1, {0x00}},
	{0x49, 1, {0x03}},
	{0x30, 1, {0x0b}},
	{0x33, 2, {0x00, 0x57}},
	{0x3c, 2, {0x00, 0x68}},
	{0x43, 1, {0xb0}},
	{0x44, 1, {0x30}},
	{0x3e, 5, {0x00, 0x02, 0x08, 0x0d, 0x11}},
	{0x3f, 14, {0x15, 0x2c, 0x34, 0x38, 0x38, 0x54, 0x5c, 0x66, 0x7c, 0x7d, 0x88, 0x93, 0xad, 0xab}},
	{0x40, 9, {0x56, 0x5b, 0x62, 0x65, 0x00, 0x02, 0x08, 0x0d, 0x11}},
	{0x41, 14, {0x15, 0x2c, 0x34, 0x38, 0x38, 0x54, 0x5c, 0x66, 0x7c, 0x7d, 0x88, 0x93, 0xad, 0xab}},
	{0x42, 4, {0x56, 0x5b, 0x62, 0x65}},
	{0x45, 1, {0x43}},
	{0x46, 1, {0x5a}},
	{0x48, 1, {0x28}},
	{0x49, 1, {0x29}},
	{0x4a, 1, {0x1b}},
	{0x4e, 1, {0x0a}},
	{0x4f, 1, {0x96}},
	{0x50, 1, {0x50}},
	{0x5a, 1, {0x04}},
	{0x5b, 1, {0x43}},
	{0x60, 1, {0x07}},
	{0x61, 1, {0x28}},
	{0x67, 1, {0x13}},
	{0x30, 1, {0x0c}},
	{0x4a, 1, {0xab}},
	{0x4b, 1, {0xd3}},
	{0x32, 1, {0x62}},
	{0x42, 1, {0x34}},
	{0x5e, 1, {0x00}},
	{0x6a, 1, {0x7f}},
	{0x62, 1, {0x41}},
	{0x71, 1, {0x34}},
	{0x30, 1, {0x0d}},
	{0x4c, 1, {0x74}},
	{0x30, 1, {0x08}},
	{0x52, 1, {0xc3}},
	{0x54, 1, {0x20}},
	{0x30, 1, {0x08}},
	{0x30, 1, {0x00}},
	{0x36, 1, {0x03}},
	{0x11, 0, {}},
	{REGFLAG_DELAY, 120, {}},
	{0x29, 0, {}},
	{REGFLAG_DELAY, 20, {}},
	{0x35, 1, {0x00}},
	{0x30, 1, {0x0c}},
	{0x4a, 1, {0xab}},
	{0x4b, 1, {0xd3}},
	{0x30, 1, {0x00}},
	{REGFLAG_END_OF_TABLE, 0x00, {}}
};

static struct LCM_setting_table lcm_suspend_setting[] = {
	{0x28, 0, {}},
	{REGFLAG_DELAY, 50, {}},
	{0x10, 0, {}},
	{REGFLAG_DELAY, 150, {}},
	{REGFLAG_END_OF_TABLE, 0x00, {}}
};

static struct LCM_setting_table bl_level[] = {
	{0x51, 1, {0xFF}},
	{REGFLAG_END_OF_TABLE, 0x00, {}}
};

static void push_table(void *cmdq, struct LCM_setting_table *table,
		       unsigned int count, unsigned char force_update)
{
	unsigned int i;
	unsigned int cmd;

	for (i = 0; i < count; i++) {
		cmd = table[i].cmd;
		switch (cmd) {
		case REGFLAG_DELAY:
			MDELAY(table[i].count);
			break;
		case REGFLAG_UDELAY:
			UDELAY(table[i].count);
			break;
		case REGFLAG_END_OF_TABLE:
			return;
		default:
			dsi_set_cmdq_V22(cmdq, cmd, table[i].count,
					 table[i].para_list, force_update);
			break;
		}
	}
}

static void lcm_set_util_funcs(const struct LCM_UTIL_FUNCS *util)
{
	memcpy(&lcm_util, util, sizeof(struct LCM_UTIL_FUNCS));
}

static void lcm_get_params(struct LCM_PARAMS *params)
{
	memset(params, 0, sizeof(struct LCM_PARAMS));

	params->type = LCM_TYPE_DSI;
	params->width = FRAME_WIDTH;
	params->height = FRAME_HEIGHT;
	params->density = 240;
	params->physical_width = 135;
	params->physical_height = 218;
	params->physical_width_um = 135410;
	params->physical_height_um = 218000;
	params->max_refresh_rate = 60;
	params->min_refresh_rate = 45;

	params->dsi.mode = SYNC_PULSE_VDO_MODE;
	params->dsi.LANE_NUM = LCM_FOUR_LANE;
	params->dsi.data_format.color_order = LCM_COLOR_ORDER_RGB;
	params->dsi.data_format.trans_seq = LCM_DSI_TRANS_SEQ_MSB_FIRST;
	params->dsi.data_format.padding = LCM_DSI_PADDING_ON_LSB;
	params->dsi.data_format.format = LCM_DSI_FORMAT_RGB888;
	params->dsi.packet_size = 256;
	params->dsi.PS = LCM_PACKED_PS_24BIT_RGB888;

	params->dsi.vertical_sync_active = 8;
	params->dsi.vertical_backporch = 38;
	params->dsi.vertical_frontporch = 140;
	params->dsi.vertical_frontporch_for_low_power = 620;
	params->dsi.vertical_active_line = FRAME_HEIGHT;

	params->dsi.horizontal_sync_active = 40;
	params->dsi.horizontal_backporch = 45;
	params->dsi.horizontal_frontporch = 45;
	params->dsi.horizontal_active_pixel = FRAME_WIDTH;

	params->dsi.CLK_HS_POST = 36;
	params->dsi.PLL_CLOCK = 261;
	params->dsi.clk_lp_per_line_enable = 0;

	params->dsi.customization_esd_check_enable = 1;
	params->dsi.esd_check_enable = 1;
	params->dsi.lcm_esd_check_table[0].cmd = 0x09;
	params->dsi.lcm_esd_check_table[0].count = 3;
	params->dsi.lcm_esd_check_table[0].para_list[0] = 0x81;
	params->dsi.lcm_esd_check_table[0].para_list[1] = 0x83;
	params->dsi.lcm_esd_check_table[0].para_list[2] = 0x06;
}

extern void jd9366t_set_reset_pin_value_for_lcd(bool val);

static void lcm_init_power(void)
{
}

static void lcm_suspend_power(void)
{
	jd9366t_set_reset_pin_value_for_lcd(false);
}

static void lcm_resume_power(void)
{
	SET_RESET_PIN(0);
}

static void lcm_init(void)
{
	SET_RESET_PIN(0);
	MDELAY(15);
	SET_RESET_PIN(1);
	MDELAY(10);

	push_table(NULL, init_setting_vdo, ARRAY_SIZE(init_setting_vdo), 1);
	jd9366t_set_reset_pin_value_for_lcd(true);
}

static void lcm_suspend(void)
{
	push_table(NULL, lcm_suspend_setting, ARRAY_SIZE(lcm_suspend_setting), 1);
}

static void lcm_resume(void)
{
	lcm_init();
}

static unsigned int lcm_compare_id(void)
{
	unsigned char buffer[2] = {0};
	unsigned int array[16];

	SET_RESET_PIN(1);
	MDELAY(1);
	SET_RESET_PIN(0);
	MDELAY(1);
	SET_RESET_PIN(1);
	MDELAY(20);

	array[0] = 0x00023700;
	dsi_set_cmdq(array, 1, 1);
	read_reg_v2(0xDA, buffer, 2);

	pr_info("[LCM] jd9366tc_hd_dsi_vdo_jadard_innolux_t402aa id = 0x%02x\n", buffer[0]);
	return (buffer[0] == 0x08) ? 1 : 0;
}

static void lcm_setbacklight_cmdq(void *handle, unsigned int level)
{
	bl_level[0].para_list[0] = level;
	push_table(handle, bl_level, ARRAY_SIZE(bl_level), 1);
}

struct LCM_DRIVER jd9366tc_hd_dsi_vdo_jadard_innolux_t402aa_lcm_drv = {
	.name = "jd9366tc_hd_dsi_vdo_jadard_innolux_t402aa_drv",
	.set_util_funcs = lcm_set_util_funcs,
	.get_params = lcm_get_params,
	.init = lcm_init,
	.suspend = lcm_suspend,
	.resume = lcm_resume,
	.init_power = lcm_init_power,
	.suspend_power = lcm_suspend_power,
	.resume_power = lcm_resume_power,
	.compare_id = lcm_compare_id,
	.set_backlight_cmdq = lcm_setbacklight_cmdq,
};
