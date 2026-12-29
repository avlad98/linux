// SPDX-License-Identifier: GPL-2.0
/* Test only: GPU supply (PMI8994 S2) in mV. Never above the stock 1015 mV; back to 1015 on unload. */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/spmi.h>
#define VSET 0x1741	/* 80 mV + 5 mV steps */
static struct spmi_device *s; static struct regmap *m; static unsigned int mv = 1015;
static int set_mv(const char *v, const struct kernel_param *kp)
{
	unsigned int n, r; int rc = kstrtouint(v, 0, &n);
	if (rc) return rc;
	if (n < 600 || n > 1015 || n % 5) return -EINVAL;
	if (!m) return -ENODEV;
	rc = regmap_write(m, VSET, (n - 80) / 5) ?: regmap_read(m, VSET, &r);
	if (!rc) mv = 80 + r * 5;
	return rc;
}
static const struct kernel_param_ops ops = { .set = set_mv, .get = param_get_uint };
module_param_cb(mv, &ops, &mv, 0600);
static int __init t_init(void)
{
	struct device_node *arb = of_find_compatible_node(NULL, NULL, "qcom,spmi-pmic-arb"), *np; u32 sid; unsigned int a = 0, b = 0;
	for_each_available_child_of_node(arb, np) if (!of_property_read_u32_index(np, "reg", 0, &sid) && sid == 3) { s = spmi_find_device_by_of_node(np); of_node_put(np); break; }
	of_node_put(arb); if (!s) return -ENODEV;
	m = dev_get_regmap(&s->dev, NULL);
	if (!m || regmap_read(m, 0x1740, &a) || regmap_read(m, VSET, &b) || a || b != 187) { pr_err("gfxv: unexpected supply state %x %x\n", a, b); m = NULL; put_device(&s->dev); return -ENODEV; }
	return 0;
}
static void __exit t_exit(void) { regmap_write(m, VSET, 187); put_device(&s->dev); }
module_init(t_init); module_exit(t_exit); MODULE_DESCRIPTION("GPU voltage test"); MODULE_LICENSE("GPL");
