// SPDX-License-Identifier: GPL-2.0
/* TEST ONLY: loading this hangs all CPUs at once. nosoc=1 also stops the SoC watchdog, so only the power chip can help. */
#include <linux/cpu.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/stop_machine.h>
static bool nosoc;
module_param(nosoc, bool, 0);
static void __iomem *wdt;
static int hang(void *unused)
{
	if (nosoc)
		writel(0, wdt + 0x08);
	for (;;)
		cpu_relax();
	return 0;
}
static int __init hangtest_init(void)
{
	wdt = ioremap(0x09830000, 0x1000);
	if (!wdt)
		return -ENOMEM;
	return stop_machine(hang, NULL, cpu_online_mask);
}
module_init(hangtest_init);
MODULE_DESCRIPTION("hang test");
MODULE_LICENSE("GPL");
