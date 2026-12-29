// SPDX-License-Identifier: GPL-2.0
/* MSM8996: read or set the droop detector (ACD) of each CPU cluster. It can get stuck and halve the clock. cat regs; echo "CPU REG VALUE" > regs (slow the CPU down first) */
#include <linux/cpufreq.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/smp.h>
#include <soc/qcom/kryo-l2-accessors.h>
struct rw { u32 reg, val; };
static void rd(void *p) { struct rw *r = p; r->val = kryo_l2_get_indirect_reg(r->reg); }
static void wr(void *p) { struct rw *r = p; kryo_l2_set_indirect_reg(r->reg, r->val); }
static int regs_get(char *b, const struct kernel_param *kp)
{
	static const u32 l[] = { 0x580, 0x581, 0x584, 0x589 };
	int c, i, n = 0;
	for (c = 0; c < 4; c += 2) {
		n += sysfs_emit_at(b, n, "cpu%d:", c);
		for (i = 0; i < 4; i++) {
			struct rw r = { l[i] };
			smp_call_function_single(c, rd, &r, 1);
			n += sysfs_emit_at(b, n, " %x=%08x", l[i], r.val);
		}
		n += sysfs_emit_at(b, n, "\n");
	}
	return n;
}
static int regs_set(const char *s, const struct kernel_param *kp)
{
	struct rw r; int c;
	if (sscanf(s, "%d %x %x", &c, &r.reg, &r.val) != 3 || (c != 0 && c != 2) || (r.reg != 0x580 && r.reg != 0x581 && r.reg != 0x584 && r.reg != 0x589))
		return -EINVAL;
	return smp_call_function_single(c, wr, &r, 1);
}
static const struct kernel_param_ops ops = { .get = regs_get, .set = regs_set };
module_param_cb(regs, &ops, NULL, 0600);
/*
 * echo 1 > fix: switch the detector off for good. With it off, any speed below 600 MHz (the PLL/2 path of
 * clk-cpu-8996) resets the phone, so those speeds are first replaced in the cpufreq tables by the lowest safe one, where not even
 * the thermal limits can pick them. Cap the CPUs at 600-1000 MHz before, or this returns -EAGAIN.
 */
#define PATH_KHZ 600000
static int drop_low(int cpu)
{
	struct cpufreq_policy *p = cpufreq_cpu_get(cpu);
	struct cpufreq_frequency_table *t;
	unsigned int low = ~0U;
	int i, ret = -EAGAIN;

	if (!p)
		return -ENODEV;
	down_write(&p->rwsem);
	cpufreq_for_each_valid_entry(t, p->freq_table)
		if (t->frequency >= PATH_KHZ)
			low = min(low, t->frequency);
	/* Not marked invalid: the deepest thermal states would then set no limit at all */
	cpufreq_for_each_valid_entry(t, p->freq_table)
		if (t->frequency < PATH_KHZ)
			t->frequency = low;
	p->cpuinfo.min_freq = low;
	up_write(&p->rwsem);
	cpufreq_update_policy(cpu);
	for (i = 0; i < 50 && ret; i++) {
		msleep(20);
		if (cpufreq_quick_get(cpu) >= PATH_KHZ && cpufreq_quick_get(cpu) <= 1000000)
			ret = 0;
	}
	cpufreq_cpu_put(p);
	return ret;
}
static int fix_set(const char *s, const struct kernel_param *kp)
{
	struct rw r = { 0x580, 0 };
	int c, ret;

	if (!sysfs_streq(s, "1"))
		return -EINVAL;
	for (c = 0; c < 4; c += 2) {
		ret = drop_low(c);
		if (ret)
			return ret;
	}
	for (c = 0; c < 4; c += 2)
		smp_call_function_single(c, wr, &r, 1);
	pr_info("kryo_acd: droop detector off, no CPU speeds below 600 MHz\n");
	return 0;
}
static const struct kernel_param_ops fix_ops = { .set = fix_set };
module_param_cb(fix, &fix_ops, NULL, 0200);
MODULE_DESCRIPTION("MSM8996 CPU droop detector access");
MODULE_LICENSE("GPL");
