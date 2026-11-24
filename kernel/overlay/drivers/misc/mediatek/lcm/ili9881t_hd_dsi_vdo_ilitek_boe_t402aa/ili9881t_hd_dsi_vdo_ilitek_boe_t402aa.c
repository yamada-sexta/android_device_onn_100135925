// SPDX-License-Identifier: GPL-2.0
/*
 * Panel driver for onn 100135925 (t402aa): ili9881t_hd_dsi_vdo_ilitek_boe_t402aa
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
	{0xff, 3, {0x98, 0x81, 0x01}},
	{0x00, 1, {0x48}},
	{0x01, 1, {0x13}},
	{0x02, 1, {0x00}},
	{0x03, 1, {0x00}},
	{0x04, 1, {0x13}},
	{0x05, 1, {0x13}},
	{0x06, 1, {0x00}},
	{0x07, 1, {0x00}},
	{0x08, 1, {0x84}},
	{0x09, 1, {0x0f}},
	{0x0a, 1, {0x71}},
	{0x0b, 1, {0x00}},
	{0x0c, 1, {0x0c}},
	{0x0d, 1, {0x0c}},
	{0x0e, 1, {0x00}},
	{0x0f, 1, {0x00}},
	{0x31, 1, {0x00}},
	{0x32, 1, {0x00}},
	{0x33, 1, {0x08}},
	{0x34, 1, {0x08}},
	{0x35, 1, {0x0c}},
	{0x36, 1, {0x0c}},
	{0x37, 1, {0x00}},
	{0x38, 1, {0x00}},
	{0x39, 1, {0x23}},
	{0x3a, 1, {0x23}},
	{0x3b, 1, {0x01}},
	{0x3c, 1, {0x01}},
	{0x3d, 1, {0x22}},
	{0x3e, 1, {0x22}},
	{0x3f, 1, {0x12}},
	{0x40, 1, {0x12}},
	{0x41, 1, {0x10}},
	{0x42, 1, {0x10}},
	{0x43, 1, {0x16}},
	{0x44, 1, {0x16}},
	{0x45, 1, {0x14}},
	{0x46, 1, {0x14}},
	{0x47, 1, {0x00}},
	{0x48, 1, {0x00}},
	{0x49, 1, {0x09}},
	{0x4a, 1, {0x09}},
	{0x4b, 1, {0x0d}},
	{0x4c, 1, {0x0d}},
	{0x4d, 1, {0x00}},
	{0x4e, 1, {0x00}},
	{0x4f, 1, {0x23}},
	{0x50, 1, {0x23}},
	{0x51, 1, {0x01}},
	{0x52, 1, {0x01}},
	{0x53, 1, {0x22}},
	{0x54, 1, {0x22}},
	{0x55, 1, {0x13}},
	{0x56, 1, {0x13}},
	{0x57, 1, {0x11}},
	{0x58, 1, {0x11}},
	{0x59, 1, {0x17}},
	{0x5a, 1, {0x17}},
	{0x5b, 1, {0x15}},
	{0x5c, 1, {0x15}},
	{0x61, 1, {0x01}},
	{0x62, 1, {0x01}},
	{0x63, 1, {0x09}},
	{0x64, 1, {0x09}},
	{0x65, 1, {0x0d}},
	{0x66, 1, {0x0d}},
	{0x67, 1, {0x00}},
	{0x68, 1, {0x00}},
	{0x69, 1, {0x23}},
	{0x6a, 1, {0x23}},
	{0x6b, 1, {0x01}},
	{0x6c, 1, {0x01}},
	{0x6d, 1, {0x22}},
	{0x6e, 1, {0x22}},
	{0x6f, 1, {0x15}},
	{0x70, 1, {0x15}},
	{0x71, 1, {0x17}},
	{0x72, 1, {0x17}},
	{0x73, 1, {0x11}},
	{0x74, 1, {0x11}},
	{0x75, 1, {0x13}},
	{0x76, 1, {0x13}},
	{0x77, 1, {0x01}},
	{0x78, 1, {0x01}},
	{0x79, 1, {0x08}},
	{0x7a, 1, {0x08}},
	{0x7b, 1, {0x0c}},
	{0x7c, 1, {0x0c}},
	{0x7d, 1, {0x00}},
	{0x7e, 1, {0x00}},
	{0x7f, 1, {0x23}},
	{0x80, 1, {0x23}},
	{0x81, 1, {0x01}},
	{0x82, 1, {0x01}},
	{0x83, 1, {0x22}},
	{0x84, 1, {0x22}},
	{0x85, 1, {0x14}},
	{0x86, 1, {0x14}},
	{0x87, 1, {0x16}},
	{0x88, 1, {0x16}},
	{0x89, 1, {0x10}},
	{0x8a, 1, {0x10}},
	{0x8b, 1, {0x12}},
	{0x8c, 1, {0x12}},
	{0xd2, 1, {0x00}},
	{0xd3, 1, {0x10}},
	{0xd5, 1, {0x55}},
	{0xd6, 1, {0x70}},
	{0xd1, 1, {0x21}},
	{0xe6, 1, {0x43}},
	{0xe7, 1, {0x50}},
	{0xd8, 1, {0x05}},
	{0xd9, 1, {0x05}},
	{0xda, 1, {0x18}},
	{0xe2, 1, {0x45}},
	{0xdc, 1, {0x00}},
	{0xdd, 1, {0x10}},
	{0xe0, 1, {0x7e}},
	{0x28, 1, {0x4c}},
	{0x29, 1, {0x98}},
	{0x2a, 1, {0x98}},
	{0x2b, 1, {0x4c}},
	{0xee, 1, {0x14}},
	{0xff, 3, {0x98, 0x81, 0x05}},
	{0x69, 1, {0x92}},
	{0x6a, 1, {0x92}},
	{0x6c, 1, {0xf1}},
	{0x72, 1, {0xf7}},
	{0x78, 1, {0x8d}},
	{0x7e, 1, {0x7f}},
	{0xa4, 1, {0x3f}},
	{0x60, 1, {0x63}},
	{0x61, 1, {0x43}},
	{0xff, 3, {0x98, 0x81, 0x06}},
	{0xd9, 1, {0x1f}},
	{0x7b, 1, {0x08}},
	{0xc0, 1, {0x00}},
	{0xc1, 1, {0x05}},
	{0xca, 1, {0x20}},
	{0xcb, 1, {0x03}},
	{0x48, 1, {0x39}},
	{0xc7, 1, {0x05}},
	{0xff, 3, {0x98, 0x81, 0x02}},
	{0x06, 1, {0x9c}},
	{0x0a, 1, {0x1b}},
	{0x0c, 1, {0x00}},
	{0x0d, 1, {0x20}},
	{0x0e, 1, {0xdc}},
	{0x39, 1, {0x01}},
	{0x3a, 1, {0x20}},
	{0x3b, 1, {0xdc}},
	{0x3c, 1, {0x9d}},
	{0x3d, 1, {0x00}},
	{0x3e, 1, {0xa7}},
	{0xf0, 1, {0x00}},
	{0xf1, 1, {0xca}},
	{0x40, 1, {0x4f}},
	{0xff, 3, {0x98, 0x81, 0x0b}},
	{0x9a, 1, {0xc4}},
	{0x9b, 1, {0xeb}},
	{0x9c, 1, {0x04}},
	{0x9d, 1, {0x04}},
	{0x9e, 1, {0x7b}},
	{0x9f, 1, {0x7b}},
	{0xaa, 1, {0x22}},
	{0xab, 1, {0xe0}},
	{0xff, 3, {0x98, 0x81, 0x0e}},
	{0x11, 1, {0x49}},
	{0x13, 1, {0x13}},
	{0x00, 1, {0xa0}},
	{0xff, 3, {0x98, 0x81, 0x08}},
	{0xe0, 27, {0x00, 0x00, 0x4c, 0x83, 0xc7, 0x54, 0xfd, 0x28, 0x5b, 0x84, 0xa5, 0xc3, 0xf7, 0x23, 0x4f, 0xaa, 0x7b, 0xb0, 0xd2, 0xfb, 0xff, 0x1d, 0x48, 0x7c, 0xa8, 0x03, 0xda}},
	{0xe1, 27, {0x00, 0x00, 0x4c, 0x83, 0xc7, 0x54, 0xfd, 0x28, 0x5b, 0x84, 0xa5, 0xc3, 0xf7, 0x23, 0x4f, 0xaa, 0x7b, 0xb0, 0xd2, 0xfb, 0xff, 0x1d, 0x48, 0x7c, 0xa8, 0x03, 0xda}},
	{0xff, 3, {0x98, 0x81, 0x00}},
	{0x36, 1, {0x03}},
	{0x35, 1, {0x00}},
	{0x11, 1, {0x00}},
	{REGFLAG_DELAY, 120, {}},
	{0x29, 1, {0x00}},
	{REGFLAG_DELAY, 20, {}},
	{REGFLAG_END_OF_TABLE, 0x00, {}}
};

static struct LCM_setting_table lcm_suspend_setting[] = {
	{REGFLAG_DELAY, 6, {}},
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

	params->dsi.mode = BURST_VDO_MODE;
	params->dsi.LANE_NUM = LCM_FOUR_LANE;
	params->dsi.data_format.color_order = LCM_COLOR_ORDER_RGB;
	params->dsi.data_format.trans_seq = LCM_DSI_TRANS_SEQ_MSB_FIRST;
	params->dsi.data_format.padding = LCM_DSI_PADDING_ON_LSB;
	params->dsi.data_format.format = LCM_DSI_FORMAT_RGB888;
	params->dsi.packet_size = 256;
	params->dsi.PS = LCM_PACKED_PS_24BIT_RGB888;

	params->dsi.vertical_sync_active = 8;
	params->dsi.vertical_backporch = 24;
	params->dsi.vertical_frontporch = 220;
	params->dsi.vertical_frontporch_for_low_power = 620;
	params->dsi.vertical_active_line = FRAME_HEIGHT;

	params->dsi.horizontal_sync_active = 40;
	params->dsi.horizontal_backporch = 60;
	params->dsi.horizontal_frontporch = 60;
	params->dsi.horizontal_active_pixel = FRAME_WIDTH;

	params->dsi.CLK_HS_POST = 36;
	params->dsi.PLL_CLOCK = 279;
	params->dsi.clk_lp_per_line_enable = 0;

	params->dsi.customization_esd_check_enable = 1;
	params->dsi.esd_check_enable = 1;
	params->dsi.lcm_esd_check_table[0].cmd = 0x0a;
	params->dsi.lcm_esd_check_table[0].count = 1;
	params->dsi.lcm_esd_check_table[0].para_list[0] = 0x9c;
	params->dsi.lcm_esd_check_table[1].cmd = 0x09;
	params->dsi.lcm_esd_check_table[1].count = 3;
	params->dsi.lcm_esd_check_table[1].para_list[0] = 0x81;
	params->dsi.lcm_esd_check_table[1].para_list[1] = 0x83;
	params->dsi.lcm_esd_check_table[1].para_list[2] = 0x06;
}

static void lcm_bias_enable_local(void)
{
	disp_dts_gpio_select_state(DTS_GPIO_STATE_LCD_BIAS_ENP1);
	MDELAY(5);
	disp_dts_gpio_select_state(DTS_GPIO_STATE_LCD_BIAS_ENN1);
	MDELAY(5);
}

static void lcm_bias_disable_local(void)
{
	disp_dts_gpio_select_state(DTS_GPIO_STATE_TP_RST_OUT0);
	SET_RESET_PIN(0);
	MDELAY(3);
	disp_dts_gpio_select_state(DTS_GPIO_STATE_LCD_BIAS_ENN0);
	MDELAY(5);
	disp_dts_gpio_select_state(DTS_GPIO_STATE_LCD_BIAS_ENP0);
	MDELAY(5);
}

static void lcm_init_power(void)
{
	lcm_bias_enable_local();
}

static void lcm_suspend_power(void)
{
	lcm_bias_disable_local();
}

static void lcm_resume_power(void)
{
	lcm_bias_enable_local();
}

static void lcm_init(void)
{
	SET_RESET_PIN(0);
	MDELAY(2);
	SET_RESET_PIN(1);
	MDELAY(10);

	push_table(NULL, init_setting_vdo, ARRAY_SIZE(init_setting_vdo), 1);
	disp_dts_gpio_select_state(DTS_GPIO_STATE_TP_RST_OUT1);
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

	pr_info("[LCM] ili9881t_hd_dsi_vdo_ilitek_boe_t402aa id = 0x%02x\n", buffer[0]);
	return (buffer[0] == 0x83) ? 1 : 0;
}

static void lcm_setbacklight_cmdq(void *handle, unsigned int level)
{
	bl_level[0].para_list[0] = level;
	push_table(handle, bl_level, ARRAY_SIZE(bl_level), 1);
}

struct LCM_DRIVER ili9881t_hd_dsi_vdo_ilitek_boe_t402aa_lcm_drv = {
	.name = "ili9881t_hd_dsi_vdo_ilitek_boe_t402aa_drv",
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
