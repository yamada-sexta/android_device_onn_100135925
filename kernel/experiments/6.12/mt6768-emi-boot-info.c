// SPDX-License-Identifier: GPL-2.0-only
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/types.h>
#include <soc/mediatek/dramc.h>

static unsigned int boot_dram_type;

unsigned int mtk_dramc_get_ddr_type(void)
{
	return boot_dram_type;
}
EXPORT_SYMBOL(mtk_dramc_get_ddr_type);

static int __init mt6768_emi_boot_info_init(void)
{
	struct device_node *node;
	u32 type_word;
	int ret;

	node = of_find_compatible_node(NULL, NULL, "mediatek,emi");
	if (!node)
		return -ENODEV;

	ret = of_property_read_u32(node, "emi_info,dram_type", &type_word);
	of_node_put(node);
	if (ret)
		return ret;

	/* LK uses the legacy MT6768 enum. MMQoS uses the common enum. */
	switch (type_word & 0xf) {
	case 1:
		boot_dram_type = TYPE_LPDDR3;
		break;
	case 2:
		boot_dram_type = TYPE_LPDDR4;
		break;
	case 3:
		boot_dram_type = TYPE_LPDDR4X;
		break;
	default:
		return -ENODEV;
	}

	pr_info("MT6768 EMI boot DRAM type %#x mapped to %u\n",
		type_word & 0xf, boot_dram_type);
	return 0;
}

static void __exit mt6768_emi_boot_info_exit(void)
{
}

module_init(mt6768_emi_boot_info_init);
module_exit(mt6768_emi_boot_info_exit);
MODULE_DESCRIPTION("MT6768 DRAM type from the bootloader EMI data");
MODULE_LICENSE("GPL");
