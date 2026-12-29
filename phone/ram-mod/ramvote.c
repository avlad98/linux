// SPDX-License-Identifier: GPL-2.0
/* Test helper: hold a CPU->DDR bandwidth vote. echo <MHz> > /sys/module/ramvote/parameters/mhz */
#include <linux/interconnect.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <dt-bindings/interconnect/qcom,msm8996.h>

static struct platform_device *pdev;
static struct icc_path *path;
static struct of_changeset cs;
static struct device_node *np;
static unsigned int mhz;

static int set_mhz(const char *val, const struct kernel_param *kp)
{
	unsigned int v;
	int rc = kstrtouint(val, 0, &v);

	if (rc)
		return rc;
	if (v > 1804)	/* highest stock step */
		return -EINVAL;
	if (path)
		rc = icc_set_bw(path, 0, v * 8000);	/* 8 bytes per clock, kBps */
	if (!rc)
		mhz = v;
	return rc;
}
static const struct kernel_param_ops mhz_ops = { .set = set_mhz, .get = param_get_uint };
module_param_cb(mhz, &mhz_ops, &mhz, 0644);

static int __init rv_init(void)
{
	struct device_node *bimc;
	u32 prop[4];
	int rc = -ENODEV;

	if (!of_machine_is_compatible("asus,zs570kl"))
		return -ENODEV;
	bimc = of_find_compatible_node(NULL, NULL, "qcom,msm8996-bimc");
	if (!bimc || !bimc->phandle)
		return -ENODEV;
	prop[0] = prop[2] = bimc->phandle;
	prop[1] = MASTER_AMPSS_M0;
	prop[3] = SLAVE_EBI_CH0;
	of_node_put(bimc);

	pdev = platform_device_alloc("ramvote", PLATFORM_DEVID_NONE);
	if (!pdev)
		return -ENOMEM;
	of_changeset_init(&cs);
	np = of_changeset_create_node(&cs, of_root, "ddr-vote-paths");
	if (!np)
		goto put;
	rc = of_changeset_add_prop_u32_array(&cs, np, "interconnects", prop, 4);
	if (!rc)
		rc = of_changeset_apply(&cs);
	if (rc)
		goto destroy;
	pdev->dev.of_node = of_node_get(np);
	rc = platform_device_add(pdev);
	if (rc)
		goto revert;
	path = of_icc_get_by_index(&pdev->dev, 0);
	if (IS_ERR_OR_NULL(path)) {
		rc = path ? PTR_ERR(path) : -ENODEV;
		path = NULL;
		platform_device_del(pdev);
		goto revert;
	}
	return mhz ? icc_set_bw(path, 0, mhz * 8000) : 0;
revert:
	of_changeset_revert(&cs);
destroy:
	of_changeset_destroy(&cs);
put:
	platform_device_put(pdev);
	return rc;
}
module_init(rv_init);

static void __exit rv_exit(void)
{
	icc_set_bw(path, 0, 0);
	icc_put(path);
	platform_device_unregister(pdev);
	of_changeset_revert(&cs);
	of_changeset_destroy(&cs);
}
module_exit(rv_exit);
MODULE_DESCRIPTION("MSM8996 DDR vote test");
MODULE_LICENSE("GPL");
