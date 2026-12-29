// SPDX-License-Identifier: GPL-2.0
/*
 * ZenFone 3 Deluxe and OnePlus 3T: the charger refuses to start charging when the battery is close to the float voltage.
 * With the float voltage lowered to 3.92 V that kept the ZenFone's battery at 18% from charging after a restart. Switch
 * that rule off (PMI8996 0x10fc bit 0). Not needed once the kernel's zs570kl_battery / op3t_smbchg has CFG2_INHIBIT.
 *
 * The input current measurement (AICL) can also end at its lowest step, 300 mA, although the charger gives 2 A:
 * seen after the input was paused and after a restart. The battery then empties under load. Measure again then.
 */
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/spmi.h>
#include <linux/workqueue.h>

static struct spmi_device *sdev;
static struct regmap *map;
static void check(struct work_struct *work);
static DECLARE_DELAYED_WORK(checker, check);

static int sec_bits(unsigned int reg, unsigned int mask, unsigned int val)
{
	int rc = regmap_write(map, (reg & 0xff00) + 0xd0, 0xa5);	/* unlock the next write */

	return rc ?: regmap_update_bits(map, reg, mask, val);
}

static void check(struct work_struct *work)
{
	unsigned int sts, cmd, il, aicl;

	if (!regmap_read(map, 0x1310, &sts) && !regmap_read(map, 0x1340, &cmd) &&
	    !regmap_read(map, 0x13f2, &il) && !regmap_read(map, 0x1307, &aicl) &&
	    (sts & BIT(2)) && !(sts & BIT(0)) &&	/* charger there, voltage fine */
	    (cmd & (BIT(4) | BIT(0))) == BIT(0) &&	/* not paused, wall charger limit in use */
	    (il & 0x1f) == 20 && (aicl & 0x3f) == 0x20) {	/* 2 A allowed, settled at the lowest step */
		sec_bits(0x13f3, BIT(2), 0);
		msleep(50);
		sec_bits(0x13f3, BIT(2), BIT(2));
		msleep(3000);
		regmap_read(map, 0x1307, &aicl);
		pr_info("chgstart: input current was at its lowest step, measured again: %#x\n", aicl);
	}
	schedule_delayed_work(&checker, 30 * HZ);
}

static int __init chgstart_init(void)
{
	struct device_node *np;
	unsigned int v = 0;
	u32 sid;
	int rc;

	if (!of_machine_is_compatible("asus,zs570kl") && !of_machine_is_compatible("oneplus,oneplus3t"))
		return -ENODEV;
	for_each_compatible_node(np, NULL, "qcom,spmi-pmic") {
		if (of_property_read_u32_index(np, "reg", 0, &sid) || sid != 2)
			continue;
		sdev = spmi_find_device_by_of_node(np);
		of_node_put(np);
		break;
	}
	if (!sdev)
		return -ENODEV;
	map = dev_get_regmap(&sdev->dev, NULL);
	rc = map ? sec_bits(0x10fc, BIT(0), 0) : -ENODEV;
	rc = rc ?: regmap_read(map, 0x10fc, &v);
	pr_info("chgstart: %d, charger setting 0x10fc is now %#x\n", rc, v);
	if (rc)
		put_device(&sdev->dev);
	else
		schedule_delayed_work(&checker, 5 * HZ);
	return rc;
}
module_init(chgstart_init);
static void __exit chgstart_exit(void)
{
	cancel_delayed_work_sync(&checker);
	put_device(&sdev->dev);
}
module_exit(chgstart_exit);
MODULE_DESCRIPTION("PMI8996: start charging also close to the float voltage");
MODULE_LICENSE("GPL");
