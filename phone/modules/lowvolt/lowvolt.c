// SPDX-License-Identifier: GPL-2.0
/*
 * MSM8996/MSM8996Pro: CPU voltages below 850 mV.
 *
 * The CPU cache arrays run from VDD_APCC (PM8994 S11, the CPU voltage) or from VDD_MX (S2), selected by the
 * "APM" switch. Mainline leaves them on VDD_APCC, which then must stay at 850 mV or more. While both CPU
 * clusters run at max_khz or slower, this module puts the arrays on VDD_MX and lowers VDD_APCC to what the
 * factory measured for this chip (CPR open loop fuses) plus a margin. Before either cluster goes faster,
 * the voltage is raised and the arrays go back. The voltage driver itself never asks for less than its table,
 * so whatever it writes in between is only higher. Switch steps for HMSS 1.2 and later: Qualcomm's msm-apm driver.
 */
#include <linux/arm-smccc.h>
#include <linux/cpufreq.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/pm_runtime.h>
#include <linux/reboot.h>
#include <linux/smp.h>
#include <linux/workqueue.h>
#include <dt-bindings/power/qcom-rpmpd.h>

#define APM_MODE	0x98
#define APM_MODE_MX	0x00
#define APM_MODE_APCC	0x10
#define APM_STS		0xa8
#define APM_STS_MASK	0x0f
#define APM_DONE_MX	0x00
#define APM_DONE_APCC	0x03
#define HMSS_VERSION	0xfd0
#define HMSS_1P2	0x10020000

#define SAW_RST		0x18
#define SAW_VCTL	0x1c
#define SAW_STS		0x14
#define SAW_DATA_3	0x4c
#define SAW_SEL_MASK	0x700ff
#define AVS_EN		0x1
#define AVS_TGGL	0x8000000
#define AVS_CLEAR	0x7efc00
#define SAW_AVS		0x20

#define SWITCH_MV	890	/* where the switch is thrown; must be 850 or more */
#define LOWER_MS	20
#define LOWEST_MV	710	/* below 700 the cache timing would have to change too */
#define MV(sel)		(80 + 5 * (int)(sel))
#define SEL(mv)		(((mv) - 80 + 4) / 5)

/* kHz and factory mV of the SVS, nominal and turbo points of each cluster; here an OnePlus 3T. modules/lowvolt/fuse2.py reads them */
static int f0[3] = { 902400, 1286400, 2188800 }, v0[3] = { 635, 725, 860 };
static int f1[3] = { 979200, 1363200, 2342400 }, v1[3] = { 645, 715, 1020 };
module_param_array(f0, int, NULL, 0444);
module_param_array(v0, int, NULL, 0444);
module_param_array(f1, int, NULL, 0444);
module_param_array(v1, int, NULL, 0444);
static int margin_mv = 20;
static int max_khz = 1800000;

static void __iomem *glb, *csr, *saw;
static struct platform_device *mx;
static DEFINE_MUTEX(lock);
static unsigned int khz[2];	/* the highest speed each cluster may have right now */
static bool enabled, on_mx, override;
static unsigned long switches, failures;

struct vset { int sel; bool ok; };

/* Same steps as spmi_saw_set_vdd() in the regulator driver; on CPU 0, as there */
static void saw_write(void *p)
{
	struct vset *s = p;
	u32 avs = readl(saw + SAW_AVS), sts = 0;
	bool avs_on = avs & AVS_EN;
	int i;

	if (avs_on) {
		avs &= ~AVS_TGGL;
		writel(avs, saw + SAW_AVS);
	}
	writel(1, saw + SAW_RST);
	writel((readl(saw + SAW_VCTL) & ~SAW_SEL_MASK) | s->sel, saw + SAW_VCTL);
	writel((readl(saw + SAW_DATA_3) & ~SAW_SEL_MASK) | s->sel, saw + SAW_DATA_3);
	for (i = 0; i < 200; i++) {
		sts = readl(saw + SAW_STS) & 0xff;
		if (sts == s->sel) {
			s->ok = true;
			break;
		}
		udelay(1);
	}
	if (avs_on) {
		sts &= 0x3f;
		avs = (avs & ~AVS_CLEAR) | (sts - 4) << 10 | sts << 17 | AVS_TGGL;
		writel(avs, saw + SAW_AVS);
	}
}

static int now_mv(void)
{
	return MV(readl(saw + SAW_STS) & 0xff);
}

static int send(int mv)
{
	struct vset s = { .sel = SEL(mv) };

	smp_call_function_single(0, saw_write, &s, 1);
	/* The controller reports success at once, but the power chip loses a command that follows too soon. */
	usleep_range(80, 120);
	return s.ok ? 0 : -ETIMEDOUT;
}

static int set_mv(int mv)
{
	int cur = now_mv(), start = cur, rc;

	mv = clamp(mv, LOWEST_MV, 1000);
	usleep_range(80, 120);	/* the regulator driver may just have sent one */
	while (cur != mv) {
		cur = mv > cur ? min(cur + 50, mv) : max(cur - 50, mv);
		rc = send(cur);
		if (rc)
			return rc;
	}
	/* Too low is the dangerous side, so send that one twice */
	return mv >= start ? send(mv) : 0;
}

/*
 * MSM8996 (not Pro): the firmware must put the CPU clocks on GPLL0 while the arrays change over
 * (qcom,clock-source-override in the stock device tree). With mainline's clock setup that call resets the ZenFone,
 * and the switch works without it (602 times under load, 0 errors), so it is off unless clock_step is set.
 */
static int clocks_to_gpll0(bool on)
{
	struct arm_smccc_res res;

	if (!override)
		return 0;
	arm_smccc_smc(0xC4000020, 3, on ? 0 : 1, 0, 0, 0, 0, 0, &res);
	return res.a0 ? -EIO : 0;
}

/* Only at 850 mV or more */
static int apm_switch(bool to_mx)
{
	u32 done = to_mx ? APM_DONE_MX : APM_DONE_APCC;
	unsigned long flags;
	int i, rc = -ETIMEDOUT;

	if (now_mv() < 850)
		return -EINVAL;
	local_irq_save(flags);
	if (clocks_to_gpll0(true)) {
		clocks_to_gpll0(false);
		local_irq_restore(flags);
		pr_err("lowvolt: the firmware refused the clock switch\n");
		return -EIO;
	}
	writel(to_mx ? APM_MODE_MX : APM_MODE_APCC, glb + APM_MODE);
	for (i = 0; i < 50 && rc; i++) {
		if ((readl(glb + APM_STS) & APM_STS_MASK) == done)
			rc = 0;
		else
			udelay(1);
	}
	if (clocks_to_gpll0(false))
		pr_err_once("lowvolt: the firmware did not switch the clocks back\n");
	local_irq_restore(flags);
	switches++;
	if (rc)
		pr_err("lowvolt: switch to %s timed out, status %#x\n", to_mx ? "MX" : "APCC", readl(glb + APM_STS));
	return rc;
}

static int need_mv(int c)
{
	int *f = c ? f1 : f0, *v = c ? v1 : v0, k = khz[c], mv;

	if (k <= f[0])
		mv = v[0];
	else if (k <= f[1])
		mv = v[0] + DIV_ROUND_UP((v[1] - v[0]) * ((k - f[0]) / 1000), (f[1] - f[0]) / 1000);
	else
		mv = v[1] + DIV_ROUND_UP((v[2] - v[1]) * ((k - f[1]) / 1000), (f[2] - f[1]) / 1000);
	return roundup(mv + margin_mv, 5);
}

/* Lock held */
static int leave(void)
{
	int rc = 0;

	if (!on_mx)
		return 0;
	if (now_mv() < SWITCH_MV)
		rc = set_mv(SWITCH_MV);
	rc = rc ?: apm_switch(false);
	if (!rc)
		on_mx = false;
	return rc;
}

static void apply(bool may_lower)
{
	int mv, rc = 0;

	if (!enabled || max(khz[0], khz[1]) > max_khz) {
		rc = leave();
		goto out;
	}
	mv = max(need_mv(0), need_mv(1));
	if (mv > SWITCH_MV) {
		rc = leave();
		goto out;
	}
	if (!on_mx) {
		if (!may_lower)
			return;
		if (now_mv() < SWITCH_MV)
			rc = set_mv(SWITCH_MV);
		rc = rc ?: apm_switch(true);
		if (rc)
			goto out;
		on_mx = true;
	}
	if (mv > now_mv() || may_lower)
		rc = set_mv(mv);
out:
	if (rc) {
		failures++;
		if (enabled) {
			enabled = false;
			pr_err("lowvolt: failed (%d), going back to the normal voltage\n", rc);
			if (now_mv() < SWITCH_MV)
				set_mv(SWITCH_MV);
			leave();
		}
	}
}

static void lower(struct work_struct *work)
{
	mutex_lock(&lock);
	apply(true);
	mutex_unlock(&lock);
}
static DECLARE_DELAYED_WORK(lowerer, lower);

static int notify(struct notifier_block *nb, unsigned long what, void *data)
{
	struct cpufreq_freqs *f = data;
	int c = f->policy->cpu >= 2;

	mutex_lock(&lock);
	if (what == CPUFREQ_PRECHANGE) {
		khz[c] = max(f->old, f->new);
		apply(false);
	} else {
		khz[c] = f->new;
		/* Raising is done at once, lowering a little later: the speed hops around a lot when idle */
		schedule_delayed_work(&lowerer, msecs_to_jiffies(LOWER_MS));
	}
	mutex_unlock(&lock);
	return NOTIFY_OK;
}
static struct notifier_block freq_nb = { .notifier_call = notify };

static int off(struct notifier_block *nb, unsigned long what, void *data)
{
	mutex_lock(&lock);
	enabled = false;
	apply(false);
	mutex_unlock(&lock);
	return NOTIFY_DONE;
}
static struct notifier_block reboot_nb = { .notifier_call = off };

static void refresh(void)	/* lock held */
{
	apply(true);
}

static int set_enabled(const char *s, const struct kernel_param *kp)
{
	bool on;
	int rc = kstrtobool(s, &on);

	if (rc || !saw)
		return rc ?: -ENODEV;
	mutex_lock(&lock);
	enabled = on;
	refresh();
	mutex_unlock(&lock);
	return on && !enabled ? -EIO : 0;
}
static const struct kernel_param_ops en_ops = { .set = set_enabled, .get = param_get_bool };
module_param_cb(enabled, &en_ops, &enabled, 0600);

static int set_num(const char *s, const struct kernel_param *kp)
{
	int v, rc = kstrtoint(s, 0, &v);

	if (rc)
		return rc;
	if (kp->arg == &margin_mv ? (v < -100 || v > 200) : (v < 600000 || v > 1800000))
		return -EINVAL;
	mutex_lock(&lock);
	*(int *)kp->arg = v;
	if (saw)
		refresh();
	mutex_unlock(&lock);
	return 0;
}
static const struct kernel_param_ops num_ops = { .set = set_num, .get = param_get_int };
module_param_cb(margin_mv, &num_ops, &margin_mv, 0600);
module_param_cb(max_khz, &num_ops, &max_khz, 0600);

/* Tests: 1 = only the clock step and back, 2 = arrays to MX and back at SWITCH_MV without voltage change */
static int set_test(const char *s, const struct kernel_param *kp)
{
	unsigned long flags;
	int rc, back;

	if (!saw || (s[0] != '1' && s[0] != '2'))
		return -EINVAL;
	mutex_lock(&lock);
	enabled = false;
	leave();
	if (s[0] == '1') {
		local_irq_save(flags);
		rc = clocks_to_gpll0(true);
		udelay(2);
		back = clocks_to_gpll0(false);
		local_irq_restore(flags);
		pr_info("lowvolt: clock step %d, back %d\n", rc, back);
	} else {
		rc = now_mv() < SWITCH_MV ? set_mv(SWITCH_MV) : 0;
		rc = rc ?: apm_switch(true);
		pr_info("lowvolt: to MX %d, status %#x\n", rc, readl(glb + APM_STS));
		rc = apm_switch(false);
		pr_info("lowvolt: to APCC %d, status %#x\n", rc, readl(glb + APM_STS));
	}
	mutex_unlock(&lock);
	return rc;
}
static const struct kernel_param_ops test_ops = { .set = set_test };
module_param_cb(test, &test_ops, NULL, 0200);
module_param_named(clock_step, override, bool, 0600);

static int get_status(char *b, const struct kernel_param *kp)
{
	return sysfs_emit(b, "arrays on %s (mode %#x status %#x), CPU %d mV, clusters %u/%u kHz, switched %lu times, failures %lu, HMSS %#x, AVS %#x\n",
			  (readl(glb + APM_STS) & APM_STS_MASK) == APM_DONE_MX ? "MX" : "APCC", readl(glb + APM_MODE), readl(glb + APM_STS),
			  now_mv(), khz[0], khz[1], switches, failures, readl(csr + HMSS_VERSION), readl(saw + SAW_AVS));
}
static const struct kernel_param_ops st_ops = { .get = get_status };
module_param_cb(status, &st_ops, NULL, 0400);

/* VDD_MX must hold the arrays at any speed up to max_khz: ask for its highest level */
static int mx_vote(void)
{
	struct of_phandle_args a = { .args_count = 1, .args = { MSM8996_VDDMX } };
	int rc;

	a.np = of_find_compatible_node(NULL, NULL, "qcom,msm8996-rpmpd");
	if (!a.np)
		return -ENODEV;
	mx = platform_device_register_simple("lowvolt-mx", -1, NULL, 0);
	if (IS_ERR(mx)) {
		of_node_put(a.np);
		return PTR_ERR(mx);
	}
	rc = of_genpd_add_device(&a, &mx->dev);
	of_node_put(a.np);
	if (rc)
		goto err;
	pm_runtime_enable(&mx->dev);
	rc = dev_pm_genpd_set_performance_state(&mx->dev, 6);
	rc = rc ?: pm_runtime_resume_and_get(&mx->dev);
	if (!rc)
		return 0;
	pm_runtime_disable(&mx->dev);
	pm_genpd_remove_device(&mx->dev);
err:
	platform_device_unregister(mx);
	return rc;
}

static void mx_unvote(void)
{
	pm_runtime_put_sync(&mx->dev);
	dev_pm_genpd_set_performance_state(&mx->dev, 0);
	pm_runtime_disable(&mx->dev);
	pm_genpd_remove_device(&mx->dev);
	platform_device_unregister(mx);
}

static int __init lv_init(void)
{
	int rc = -ENOMEM;

	if (!of_machine_is_compatible("qcom,msm8996"))
		return -ENODEV;
	glb = ioremap(0x099e0000, 0x1000);
	csr = ioremap(0x09820000, 0x1000);
	saw = ioremap(0x09a10000, 0x1000);
	if (!glb || !csr || !saw)
		goto unmap;
	rc = -ENODEV;
	if (readl(csr + HMSS_VERSION) < HMSS_1P2) {
		pr_err("lowvolt: chip version %#x needs other steps\n", readl(csr + HMSS_VERSION));
		goto unmap;
	}
	if (of_machine_is_compatible("asus,zs570kl")) {	/* MSM8996 v3, values of this very phone */
		static const int af0[] = { 844800, 1228800, 1593600 }, av0[] = { 685, 795, 860 };	/* factory: 940; correct at 865 and less, see modules/lowvolt */
		static const int af1[] = { 940800, 1248000, 2150400 }, av1[] = { 665, 745, 990 };

		memcpy(f0, af0, sizeof(f0));
		memcpy(v0, av0, sizeof(v0));
		memcpy(f1, af1, sizeof(f1));
		memcpy(v1, av1, sizeof(v1));
	}
	rc = mx_vote();
	if (rc)
		goto unmap;
	khz[0] = cpufreq_quick_get(0);
	khz[1] = cpufreq_quick_get(2);
	rc = cpufreq_register_notifier(&freq_nb, CPUFREQ_TRANSITION_NOTIFIER);
	if (rc) {
		mx_unvote();
		goto unmap;
	}
	register_reboot_notifier(&reboot_nb);
	pr_info("lowvolt: ready, arrays on %s, CPU at %d mV\n", (readl(glb + APM_STS) & 0xf) ? "APCC" : "MX", now_mv());
	return 0;
unmap:
	if (glb)
		iounmap(glb);
	if (csr)
		iounmap(csr);
	if (saw)
		iounmap(saw);
	saw = NULL;
	return rc;
}
module_init(lv_init);

static void __exit lv_exit(void)
{
	off(NULL, 0, NULL);
	unregister_reboot_notifier(&reboot_nb);
	cpufreq_unregister_notifier(&freq_nb, CPUFREQ_TRANSITION_NOTIFIER);
	cancel_delayed_work_sync(&lowerer);
	mx_unvote();
	iounmap(glb);
	iounmap(csr);
	iounmap(saw);
}
module_exit(lv_exit);
MODULE_DESCRIPTION("MSM8996 CPU voltages below 850 mV (cache arrays on VDD_MX)");
MODULE_LICENSE("GPL");
