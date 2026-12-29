// SPDX-License-Identifier: GPL-2.0
/*
 * Two more ways out of a hang on MSM8996 phones with a PM8994:
 * - the SoC watchdog also counts while the CPUs idle (bit 1 of WDT_EN)
 * - the watchdog in the power chip, which needs no SoC clock. It is fed from a
 *   kernel worker and power cycles the phone about 50 s after the last feeding.
 * It is switched off for reboot, power-off and unloading.
 */
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/reboot.h>
#include <linux/regmap.h>
#include <linux/workqueue.h>

#define WDT_BASE	0x09830000
#define WDT_EN		0x08
#define PON		0x800
#define WD_S1_TIMER	(PON + 0x54)
#define WD_S2_TIMER	(PON + 0x55)
#define WD_S2_CTL	(PON + 0x56)
#define WD_S2_CTL2	(PON + 0x57)
#define WD_PET		(PON + 0x58)
#define HARD_RESET	0x07
#define FEED_S		10

static struct regmap *map;
static void feed(struct work_struct *work);
static DECLARE_DELAYED_WORK(feeder, feed);

static void feed(struct work_struct *work)
{
	regmap_write(map, WD_PET, 1);
	schedule_delayed_work(&feeder, FEED_S * HZ);
}

static void pmic_off(void)
{
	cancel_delayed_work_sync(&feeder);
	regmap_write(map, WD_S2_CTL2, 0);
}

static int on_reboot(struct notifier_block *nb, unsigned long action, void *data)
{
	pmic_off();
	return NOTIFY_DONE;
}

static struct notifier_block reboot_nb = { .notifier_call = on_reboot };

static int __init hangguard_init(void)
{
	unsigned int s1, s2, ctl, ctl2, r1, r2;
	struct platform_device *pdev;
	struct device_node *np;
	void __iomem *wdt;
	int ret;

	np = of_find_compatible_node(NULL, NULL, "qcom,pm8916-pon");
	pdev = np ? of_find_device_by_node(np) : NULL;
	of_node_put(np);
	if (!pdev)
		return -ENODEV;
	map = dev_get_regmap(pdev->dev.parent, NULL);
	put_device(&pdev->dev);
	if (!map)
		return -ENODEV;

	ret = regmap_read(map, WD_S1_TIMER, &s1) ?: regmap_read(map, WD_S2_TIMER, &s2) ?:
	      regmap_read(map, WD_S2_CTL, &ctl) ?: regmap_read(map, WD_S2_CTL2, &ctl2) ?:
	      regmap_read(map, PON + 0x0c, &r1) ?: regmap_read(map, PON + 0x0d, &r2);
	if (ret)
		return ret;
	pr_info("hangguard: found S1 %02x S2 %02x CTL %02x CTL2 %02x, last power-off reason %02x %02x\n",
		s1, s2, ctl, ctl2, r1, r2);

	ret = regmap_write(map, WD_S2_CTL2, 0);
	usleep_range(1000, 2000);
	ret = ret ?: regmap_write(map, WD_S1_TIMER, 45) ?: regmap_write(map, WD_S2_TIMER, 5) ?:
	      regmap_write(map, WD_S2_CTL, HARD_RESET) ?: regmap_write(map, WD_PET, 1);
	if (ret)
		return ret;
	usleep_range(1000, 2000);
	ret = register_reboot_notifier(&reboot_nb) ?: regmap_write(map, WD_S2_CTL2, BIT(7));
	if (ret)
		return ret;
	schedule_delayed_work(&feeder, FEED_S * HZ);

	wdt = ioremap(WDT_BASE, 0x1000);
	if (wdt) {
		u32 en = readl(wdt + WDT_EN);

		if (en & 1)
			writel(en | 2, wdt + WDT_EN);
		pr_info("hangguard: SoC watchdog EN %x -> %x, power chip watchdog on\n",
			en, readl(wdt + WDT_EN));
		iounmap(wdt);
	}
	return 0;
}

static void __exit hangguard_exit(void)
{
	unregister_reboot_notifier(&reboot_nb);
	pmic_off();
}

module_init(hangguard_init);
module_exit(hangguard_exit);
MODULE_DESCRIPTION("Restart MSM8996 phones out of hangs");
MODULE_LICENSE("GPL");
