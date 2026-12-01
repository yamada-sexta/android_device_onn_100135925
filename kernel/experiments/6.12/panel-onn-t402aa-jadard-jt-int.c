// SPDX-License-Identifier: GPL-2.0-only
/* DRM panel for the JT INT JD9366TC fitted to the onn t402aa. */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <video/mipi_display.h>

#include <drm/drm_connector.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

#define T402AA_DSI_DELAY_MS 0x100

struct t402aa_panel {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct gpio_desc *reset;
};

struct t402aa_panel_command {
	u16 command;
	u8 size;
	u8 data[14];
};

/* Command order and delay values come from the working t402aa LCM. */
static const struct t402aa_panel_command t402aa_panel_init[] = {
	{ 0x30, 1, { 0x01 } },
	{ 0x78, 4, { 0x49, 0x61, 0x02, 0x00 } },
	{ 0x30, 1, { 0x02 } },
	{ 0x31, 1, { 0x22 } },
	{ 0x32, 1, { 0x08 } },
	{ 0x33, 1, { 0x3f } },
	{ 0x3c, 1, { 0x04 } },
	{ 0x3d, 1, { 0x78 } },
	{ 0x3e, 1, { 0x43 } },
	{ 0x3f, 1, { 0x33 } },
	{ 0x42, 1, { 0xa2 } },
	{ 0x43, 1, { 0x30 } },
	{ 0x44, 1, { 0x21 } },
	{ 0x49, 1, { 0xc0 } },
	{ 0x6d, 1, { 0x3a } },
	{ 0x6e, 1, { 0x19 } },
	{ 0x4e, 2, { 0x92, 0x92 } },
	{ 0x50, 2, { 0x92, 0x92 } },
	{ 0x55, 2, { 0xff, 0xff } },
	{ 0x56, 2, { 0x00, 0x00 } },
	{ 0x66, 2, { 0x7f, 0x7f } },
	{ 0x67, 2, { 0x7f, 0x7f } },
	{ 0x64, 3, { 0xfc, 0xff, 0x0f } },
	{ 0x65, 3, { 0xfc, 0xff, 0x0f } },
	{ 0x6f, 3, { 0x30, 0x00, 0x00 } },
	{ 0x70, 3, { 0x30, 0x00, 0x00 } },
	{ 0x41, 12, { 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x0b, 0x0b,
			   0x03, 0x03, 0x03, 0x03 } },
	{ 0x5a, 11, { 0x23, 0x23, 0x01, 0x01, 0x1f, 0x1f, 0x23, 0x23,
			   0x25, 0x25, 0x22 } },
	{ 0x5b, 11, { 0x22, 0x34, 0x34, 0x0b, 0x0b, 0x09, 0x09, 0x0f,
			   0x0f, 0x0d, 0x0d } },
	{ 0x5c, 11, { 0x23, 0x23, 0x00, 0x00, 0x1e, 0x1e, 0x23, 0x23,
			   0x25, 0x25, 0x22 } },
	{ 0x5d, 11, { 0x22, 0x34, 0x34, 0x0a, 0x0a, 0x08, 0x08, 0x0e,
			   0x0e, 0x0c, 0x0c } },
	{ 0x5e, 11, { 0x23, 0x23, 0x00, 0x00, 0x1e, 0x1e, 0x22, 0x22,
			   0x25, 0x25, 0x23 } },
	{ 0x5f, 11, { 0x23, 0x34, 0x34, 0x0c, 0x0c, 0x0e, 0x0e, 0x08,
			   0x08, 0x0a, 0x0a } },
	{ 0x60, 11, { 0x23, 0x23, 0x01, 0x01, 0x1f, 0x1f, 0x22, 0x22,
			   0x25, 0x25, 0x23 } },
	{ 0x61, 11, { 0x23, 0x34, 0x34, 0x0d, 0x0d, 0x0f, 0x0f, 0x09,
			   0x09, 0x0b, 0x0b } },
	{ 0x4c, 2, { 0x10, 0x10 } },
	{ 0x6a, 1, { 0x30 } },
	{ 0x6b, 1, { 0xa6 } },
	{ 0x30, 1, { 0x07 } },
	{ 0x31, 1, { 0xc0 } },
	{ 0x30, 1, { 0x08 } },
	{ 0x33, 1, { 0x05 } },
	{ 0x40, 1, { 0x50 } },
	{ 0x41, 1, { 0x80 } },
	{ 0x42, 1, { 0x1a } },
	{ 0x47, 1, { 0x0a } },
	{ 0x48, 1, { 0x0c } },
	{ 0x50, 1, { 0x20 } },
	{ 0x5a, 1, { 0x20 } },
	{ 0x5b, 1, { 0x00 } },
	{ 0x5c, 1, { 0x53 } },
	{ 0x62, 1, { 0x04 } },
	{ 0x65, 1, { 0x5f } },
	{ 0x5d, 1, { 0x81 } },
	{ 0x5e, 1, { 0x20 } },
	{ 0x5f, 1, { 0x10 } },
	{ 0x60, 1, { 0xe1 } },
	{ 0x73, 1, { 0x01 } },
	{ 0x30, 1, { 0x0a } },
	{ 0x32, 1, { 0xff } },
	{ 0x33, 1, { 0x28 } },
	{ 0x3f, 1, { 0x74 } },
	{ 0x40, 1, { 0x22 } },
	{ 0x42, 1, { 0x66 } },
	{ 0x47, 1, { 0x20 } },
	{ 0x48, 1, { 0x80 } },
	{ 0x49, 1, { 0x03 } },
	{ 0x30, 1, { 0x0b } },
	{ 0x43, 1, { 0xaf } },
	{ 0x44, 1, { 0x2f } },
	{ 0x3e, 5, { 0x00, 0x05, 0x0f, 0x17, 0x20 } },
	{ 0x3f, 14, { 0x37, 0x52, 0x58, 0x5f, 0x5c, 0x76, 0x7b, 0x80,
			   0x8f, 0x8f, 0x98, 0x9a, 0xa9, 0xaf } },
	{ 0x40, 9, { 0x55, 0x57, 0x5f, 0x65, 0x00, 0x05, 0x0f, 0x17,
			   0x20 } },
	{ 0x41, 14, { 0x37, 0x52, 0x58, 0x5f, 0x5c, 0x76, 0x7b, 0x80,
			   0x8f, 0x8f, 0x98, 0x9a, 0xa9, 0xaf } },
	{ 0x42, 4, { 0x55, 0x57, 0x5f, 0x65 } },
	{ 0x45, 1, { 0x75 } },
	{ 0x46, 1, { 0x3a } },
	{ 0x48, 1, { 0x3f } },
	{ 0x49, 1, { 0x18 } },
	{ 0x4a, 1, { 0x2b } },
	{ 0x30, 1, { 0x0c } },
	{ 0x32, 1, { 0x62 } },
	{ 0x62, 1, { 0x40 } },
	{ 0x71, 1, { 0x67 } },
	{ 0x30, 1, { 0x0d } },
	{ 0x4c, 1, { 0x74 } },
	{ 0x30, 1, { 0x08 } },
	{ 0x52, 1, { 0xc3 } },
	{ 0x54, 1, { 0x20 } },
	{ 0x30, 1, { 0x00 } },
	{ 0x36, 1, { 0x03 } },
	{ 0x35, 1, { 0x00 } },
	{ 0x11, 0 },
	{ T402AA_DSI_DELAY_MS, 120 },
	{ 0x29, 0 },
	{ T402AA_DSI_DELAY_MS, 10 },
};

static const struct drm_display_mode t402aa_jt_int_mode = {
	.clock = 81803,
	.hdisplay = 800,
	.hsync_start = 845,
	.hsync_end = 885,
	.htotal = 930,
	.vdisplay = 1280,
	.vsync_start = 1420,
	.vsync_end = 1428,
	.vtotal = 1466,
	.width_mm = 135,
	.height_mm = 218,
	.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
};

/* Keep the fitted Jadard touch controller in sync with the stock LCM. */
extern void jd9366t_set_reset_pin_value_for_lcd(bool value);

static inline struct t402aa_panel *to_t402aa_panel(struct drm_panel *panel)
{
	return container_of(panel, struct t402aa_panel, panel);
}

static int t402aa_panel_prepare(struct drm_panel *panel)
{
	struct t402aa_panel *ctx = to_t402aa_panel(panel);
	const struct t402aa_panel_command *command;
	unsigned int i;
	int ret;

	ret = gpiod_direction_output(ctx->reset, 1);
	if (ret)
		return ret;
	usleep_range(15000, 16000);
	gpiod_set_value_cansleep(ctx->reset, 0);
	usleep_range(10000, 11000);

	for (i = 0; i < ARRAY_SIZE(t402aa_panel_init); i++) {
		command = &t402aa_panel_init[i];
		if (command->command == T402AA_DSI_DELAY_MS) {
			msleep(command->size);
			continue;
		}

		ret = mipi_dsi_dcs_write(ctx->dsi, command->command,
					 command->data, command->size);
		if (ret < 0) {
			gpiod_set_value_cansleep(ctx->reset, 1);
			jd9366t_set_reset_pin_value_for_lcd(false);
			return dev_err_probe(&ctx->dsi->dev, ret,
					     "panel command %#x failed\n",
					     command->command);
		}
	}

	jd9366t_set_reset_pin_value_for_lcd(true);
	return 0;
}

static int t402aa_panel_unprepare(struct drm_panel *panel)
{
	struct t402aa_panel *ctx = to_t402aa_panel(panel);
	int display_off, sleep;

	display_off = mipi_dsi_dcs_set_display_off(ctx->dsi);
	msleep(50);
	sleep = mipi_dsi_dcs_enter_sleep_mode(ctx->dsi);
	msleep(150);
	jd9366t_set_reset_pin_value_for_lcd(false);

	return display_off < 0 ? display_off : sleep;
}

static int t402aa_panel_set_brightness(struct drm_panel *panel, u8 brightness)
{
	struct t402aa_panel *ctx = to_t402aa_panel(panel);
	ssize_t ret;

	ret = mipi_dsi_dcs_write(ctx->dsi, MIPI_DCS_SET_DISPLAY_BRIGHTNESS,
				 &brightness, sizeof(brightness));
	return ret < 0 ? ret : 0;
}

static int t402aa_panel_enable(struct drm_panel *panel)
{
	return t402aa_panel_set_brightness(panel, 255);
}

static int t402aa_panel_disable(struct drm_panel *panel)
{
	return t402aa_panel_set_brightness(panel, 0);
}

static int t402aa_panel_get_modes(struct drm_panel *panel,
				  struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &t402aa_jt_int_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	drm_mode_probed_add(connector, mode);
	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;
	return 1;
}

static const struct drm_panel_funcs t402aa_panel_funcs = {
	.prepare = t402aa_panel_prepare,
	.unprepare = t402aa_panel_unprepare,
	.enable = t402aa_panel_enable,
	.disable = t402aa_panel_disable,
	.get_modes = t402aa_panel_get_modes,
};

static int t402aa_panel_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct t402aa_panel *ctx;
	int ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->reset = devm_gpiod_get(dev, "reset", GPIOD_ASIS);
	if (IS_ERR(ctx->reset))
		return dev_err_probe(dev, PTR_ERR(ctx->reset), "get reset GPIO\n");

	ctx->dsi = dsi;
	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_SYNC_PULSE |
			  MIPI_DSI_MODE_LPM;
	mipi_dsi_set_drvdata(dsi, ctx);

	drm_panel_init(&ctx->panel, dev, &t402aa_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);
	ret = drm_panel_of_backlight(&ctx->panel);
	if (ret)
		return dev_err_probe(dev, ret, "get panel backlight\n");
	drm_panel_add(&ctx->panel);
	ret = mipi_dsi_attach(dsi);
	if (ret)
		drm_panel_remove(&ctx->panel);

	return ret;
}

static void t402aa_panel_remove(struct mipi_dsi_device *dsi)
{
	struct t402aa_panel *ctx = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id t402aa_panel_of_match[] = {
	{ .compatible = "onn,t402aa-jadard-jt-int" },
	{ }
};
MODULE_DEVICE_TABLE(of, t402aa_panel_of_match);

static struct mipi_dsi_driver t402aa_panel_driver = {
	.probe = t402aa_panel_probe,
	.remove = t402aa_panel_remove,
	.driver = {
		.name = "panel-onn-t402aa-jadard-jt-int",
		.of_match_table = t402aa_panel_of_match,
	},
};
module_mipi_dsi_driver(t402aa_panel_driver);

MODULE_DESCRIPTION("onn t402aa JT INT JD9366TC DSI panel");
MODULE_LICENSE("GPL");
