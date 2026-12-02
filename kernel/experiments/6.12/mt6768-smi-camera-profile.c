// SPDX-License-Identifier: GPL-2.0-only
/*
 * MT6768 camera bandwidth scenarios adapted from the MediaTek SMI BWC driver.
 * Copyright (C) 2023 MediaTek Inc.
 */
#include <linux/compat.h>
#include <linux/fs.h>
#include <linux/limits.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/uaccess.h>
#include <soc/mediatek/smi.h>

#define MT6768_LARB_COUNT	5
#define MT6768_LARB_PORTS	21

/* Stock MTK_SMI_BWC_CONF has the same layout in ARM and ARM64 userspace. */
struct mt6768_bwc_config {
	__u32 scenario;
	__u32 enable;
};

#define MT6768_SMI_BWC_CONF	_IOW('O', 24, struct mt6768_bwc_config)
#define MT6768_SCEN_CAM_PREVIEW	15
#define MT6768_SCEN_CAM_CAPTURE	16
#define MT6768_SCEN_ICFP	17
#define MT6768_SCEN_COUNT	19

static const u8 camera_ostd[MT6768_LARB_COUNT][MT6768_LARB_PORTS] = {
	{ 0x1f, 0x1f, 0x1f, 7, 7, 1, 0xb, 0x1f },
	{ 3, 1, 1, 1, 1, 1, 1, 1, 6 },
	{ 6, 1, 2, 3, 1, 1, 1, 1, 1, 1, 1, 1 },
	{ 0x14, 6, 2, 2, 2, 2, 4, 2, 2, 2, 2, 2, 4, 4, 4, 2, 2, 2, 2, 2, 2 },
	{ 3, 1, 1, 1, 1, 5, 3, 1, 1, 1, 6 },
};

static const u16 common_limits[2][MT6768_LARB_COUNT] = {
	{ 0x1ba5, 0x1000, 0x15d3, 0x1000, 0x1000 },
	{ 0x1327, 0x119e, 0x1241, 0x12e6, 0x119e },
};

static struct device *larbs[MT6768_LARB_COUNT];
static unsigned int scenario_users[MT6768_SCEN_COUNT];
static DEFINE_MUTEX(profile_lock);
static bool capturing;

static void mt6768_set_camera_profile(bool active)
{
	unsigned int larb, port;

	for (larb = 0; larb < ARRAY_SIZE(larbs); larb++) {
		for (port = 0; port < ARRAY_SIZE(camera_ostd[larb]); port++) {
			if (camera_ostd[larb][port])
				mtk_smi_larb_bw_set(larbs[larb], port,
						    active ? camera_ostd[larb][port] : 0);
		}
		mtk_smi_common_bw_set(larbs[0], larb, common_limits[active][larb]);
	}

	mtk_smi_mt6768_camera_route(larbs[0], active);
	capturing = active;
	pr_info("MTK_SMI: MT6768 camera capture profile %s\n", active ? "on" : "off");
}

static long mt6768_bwc_ioctl(struct file *file, unsigned int command, unsigned long arg)
{
	struct mt6768_bwc_config request;
	unsigned int scenario;
	bool active;
	int ret = 0;

	if (command != MT6768_SMI_BWC_CONF)
		return -ENOTTY;
	if (copy_from_user(&request, (void __user *)arg, sizeof(request)))
		return -EFAULT;
	if (request.scenario >= MT6768_SCEN_COUNT || request.enable > 1)
		return -EINVAL;

	/*
	 * The stock HAL opens the device for each ioctl. Votes are paired by
	 * scenario and survive closing that short-lived descriptor.
	 */
	mutex_lock(&profile_lock);
	if (request.enable) {
		if (scenario_users[request.scenario] == UINT_MAX) {
			ret = -EOVERFLOW;
			goto unlock;
		}
		scenario_users[request.scenario]++;
	} else if (scenario_users[request.scenario]) {
		scenario_users[request.scenario]--;
	}

	for (scenario = MT6768_SCEN_COUNT - 1;
	     scenario > 0 && !scenario_users[scenario]; scenario--)
		;
	active = scenario >= MT6768_SCEN_CAM_PREVIEW && scenario <= MT6768_SCEN_ICFP;
	if (active != capturing)
		mt6768_set_camera_profile(active);
unlock:
	mutex_unlock(&profile_lock);

	return ret;
}

static const struct file_operations mt6768_bwc_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = mt6768_bwc_ioctl,
	.compat_ioctl = compat_ptr_ioctl,
};

static struct miscdevice mt6768_bwc_dev = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "MTK_SMI",
	.fops = &mt6768_bwc_fops,
	.mode = 0660,
};

static void mt6768_bwc_put_larbs(void)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(larbs); i++) {
		put_device(larbs[i]);
		larbs[i] = NULL;
	}
}

static int __init mt6768_bwc_init(void)
{
	struct platform_device *pdev;
	struct device_node *node;
	unsigned int i, id;
	int ret;

	if (!of_machine_is_compatible("onn,t402aa"))
		return -ENODEV;

	for_each_compatible_node(node, NULL, "mediatek,mt6768-smi-larb") {
		if (!of_device_is_available(node))
			continue;
		if (of_property_read_u32(node, "mediatek,larb-id", &id) ||
		    id >= ARRAY_SIZE(larbs) || larbs[id]) {
			ret = -EINVAL;
			of_node_put(node);
			goto put_larbs;
		}

		pdev = of_find_device_by_node(node);
		if (!pdev) {
			ret = -EPROBE_DEFER;
			of_node_put(node);
			goto put_larbs;
		}
		larbs[id] = &pdev->dev;
	}

	for (i = 0; i < ARRAY_SIZE(larbs); i++) {
		if (!larbs[i] || !device_is_bound(larbs[i])) {
			ret = -EPROBE_DEFER;
			goto put_larbs;
		}
	}

	ret = misc_register(&mt6768_bwc_dev);
	if (ret)
		goto put_larbs;

	return 0;

put_larbs:
	mt6768_bwc_put_larbs();
	return ret;
}

static void __exit mt6768_bwc_exit(void)
{
	misc_deregister(&mt6768_bwc_dev);
	if (capturing)
		mt6768_set_camera_profile(false);
	mt6768_bwc_put_larbs();
}

module_init(mt6768_bwc_init);
module_exit(mt6768_bwc_exit);
MODULE_DESCRIPTION("MT6768 legacy camera SMI bandwidth scenario");
MODULE_LICENSE("GPL");
