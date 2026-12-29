// SPDX-License-Identifier: GPL-2.0
/*
 * Publish how busy the Adreno GPU is. The msm driver keeps no per-client GPU
 * time on A5xx, but measures the load for devfreq. Reading
 * /sys/module/gpuload/parameters/load gives "busy_us total_us", both counting
 * up. Samples are only taken for 10 s after each read.
 */
#include <linux/devfreq.h>
#include <linux/device.h>
#include <linux/jiffies.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/workqueue.h>

#define SAMPLE_MS 50

static struct devfreq *gpu;
static DEFINE_MUTEX(lock);
static u64 busy_us, total_us;
static unsigned long until;
static ktime_t last;
static void sample(struct work_struct *work);
static DECLARE_DELAYED_WORK(sampler, sample);

static void sample(struct work_struct *work)
{
	unsigned long busy = 0, total = 0;
	ktime_t now = ktime_get();
	u64 step;

	mutex_lock(&gpu->lock);
	/* While the GPU sleeps the last status is old: that time counts as idle */
	if (!gpu->stop_polling) {
		busy = gpu->last_status.busy_time;
		total = gpu->last_status.total_time;
	}
	mutex_unlock(&gpu->lock);

	mutex_lock(&lock);
	step = ktime_us_delta(now, last);
	last = now;
	total_us += step;
	if (total)
		busy_us += div64_u64(step * min(busy, total), total);
	if (time_before(jiffies, until))
		schedule_delayed_work(&sampler, msecs_to_jiffies(SAMPLE_MS));
	mutex_unlock(&lock);
}

static int load_get(char *buf, const struct kernel_param *kp)
{
	int len;

	if (!gpu)
		return -ENODEV;
	mutex_lock(&lock);
	until = jiffies + 10 * HZ;
	if (!delayed_work_pending(&sampler)) {
		last = ktime_get();
		schedule_delayed_work(&sampler, msecs_to_jiffies(SAMPLE_MS));
	}
	len = sysfs_emit(buf, "%llu %llu\n", busy_us, total_us);
	mutex_unlock(&lock);
	return len;
}

static const struct kernel_param_ops load_ops = { .get = load_get };
module_param_cb(load, &load_ops, NULL, 0444);
MODULE_PARM_DESC(load, "busy and total GPU time in us, both counting up");

static int __init gpuload_init(void)
{
	struct device_node *np = of_find_compatible_node(NULL, NULL, "qcom,adreno");
	struct devfreq *df;

	if (!np)
		return -ENODEV;
	df = devfreq_get_devfreq_by_node(np);
	of_node_put(np);
	if (IS_ERR(df))
		return PTR_ERR(df);
	get_device(&df->dev);
	gpu = df;
	return 0;
}

static void __exit gpuload_exit(void)
{
	cancel_delayed_work_sync(&sampler);
	put_device(&gpu->dev);
}

module_init(gpuload_init);
module_exit(gpuload_exit);
MODULE_DESCRIPTION("Adreno GPU load for monitoring tools");
MODULE_LICENSE("GPL");
