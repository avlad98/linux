// SPDX-License-Identifier: GPL-2.0
/* Test knob: /sys/module/gfxv/parameters/mv sets the GPU rail, 800..1000 mV. Widens the device tree limits while loaded. */
#include <linux/err.h>
#include <linux/module.h>
#include <linux/regulator/consumer.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include "../../drivers/regulator/internal.h"
static struct regulator *reg;
static int omin, omax;
static int mv_set(const char *s, const struct kernel_param *kp)
{
	unsigned int mv;
	int rc = kstrtouint(s, 0, &mv);

	if (rc || mv < 800 || mv > 1000 || !reg)
		return rc ?: -EINVAL;
	return regulator_set_voltage(reg, mv * 1000, mv * 1000 + 4999);
}
static int mv_get(char *buf, const struct kernel_param *kp)
{
	return sprintf(buf, "%d\n", reg ? regulator_get_voltage(reg) / 1000 : 0);
}
static const struct kernel_param_ops ops = { .set = mv_set, .get = mv_get };
module_param_cb(mv, &ops, NULL, 0600);
static int __init gfxv_init(void)
{
	struct regulation_constraints *c;

	reg = regulator_get_optional(NULL, "vdd-gfx");
	if (IS_ERR(reg))
		return PTR_ERR(reg);
	c = reg->rdev->constraints;
	omin = c->min_uV; omax = c->max_uV;
	c->min_uV = 800000; c->max_uV = 1005000;
	c->valid_ops_mask |= REGULATOR_CHANGE_VOLTAGE;
	return 0;
}
static void __exit gfxv_exit(void)
{
	regulator_set_voltage(reg, omax, omax + 4999);
	reg->rdev->constraints->min_uV = omin;
	reg->rdev->constraints->max_uV = omax;
	regulator_put(reg);
}
module_init(gfxv_init);
module_exit(gfxv_exit);
MODULE_DESCRIPTION("GPU rail test knob");
MODULE_LICENSE("GPL");
