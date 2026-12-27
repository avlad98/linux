// SPDX-License-Identifier: GPL-2.0-only
/*
 * PMI8994/PMI8996 vibration motor, direct (constant voltage) mode only. With
 * qcom,wave-play-rate-us the motor is an LRA, driven by a square wave of that period.
 * Force feedback rumble device; the core switches it off after the requested time.
 */
#include <linux/bitfield.h>
#include <linux/input.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/regmap.h>
#include <linux/workqueue.h>

#define HAP_EN_CTL		0x46
#define HAP_ACT_TYPE		0x4c
#define HAP_WAV_SHAPE		0x4d
#define HAP_SEL			0x4e
#define HAP_AUTO_RES		0x4f
#define HAP_VMAX		0x51
#define HAP_ILIM		0x52
#define HAP_RATE_CFG1		0x54
#define HAP_RATE_CFG2		0x55
#define HAP_PLAY		0x70
#define HAP_ENABLE		BIT(7)
#define HAP_ACT_ERM		BIT(0)
#define HAP_WAV_SQUARE		BIT(0)
#define HAP_AUTO_RES_MODE	GENMASK(6, 4)	/* 0: fixed frequency */
#define HAP_RATE_STEP_US	5
#define HAP_SEL_SOURCE		GENMASK(5, 4)	/* 0: constant VMAX */
#define HAP_VMAX_MASK		GENMASK(5, 1)
#define HAP_VMAX_STEP_MV	116
#define HAP_ILIM_800MA		BIT(0)

struct haptics {
	struct regmap *map;
	struct work_struct work;
	u32 base, vmax_mv;
	bool on;
};

static int haptics_set(struct haptics *h, bool on)
{
	int rc;

	if (!on) {
		rc = regmap_update_bits(h->map, h->base + HAP_PLAY, HAP_ENABLE, 0);
		return regmap_update_bits(h->map, h->base + HAP_EN_CTL, HAP_ENABLE, 0) ?: rc;
	}
	rc = regmap_update_bits(h->map, h->base + HAP_EN_CTL, HAP_ENABLE, HAP_ENABLE);
	return rc ?: regmap_update_bits(h->map, h->base + HAP_PLAY, HAP_ENABLE, HAP_ENABLE);
}

static void haptics_work(struct work_struct *work)
{
	struct haptics *h = container_of(work, struct haptics, work);

	haptics_set(h, READ_ONCE(h->on));
}

static int haptics_play(struct input_dev *input, void *data, struct ff_effect *effect)
{
	struct haptics *h = input_get_drvdata(input);

	WRITE_ONCE(h->on, effect->u.rumble.strong_magnitude || effect->u.rumble.weak_magnitude);
	schedule_work(&h->work);
	return 0;
}

static void haptics_close(struct input_dev *input)
{
	struct haptics *h = input_get_drvdata(input);

	cancel_work_sync(&h->work);
	haptics_set(h, false);
}

static int haptics_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	unsigned int act, sel, vmax, ilim;
	struct input_dev *input;
	struct haptics *h;
	u32 period = 0;
	int rc;

	h = devm_kzalloc(dev, sizeof(*h), GFP_KERNEL);
	input = devm_input_allocate_device(dev);
	if (!h || !input)
		return -ENOMEM;
	h->map = dev_get_regmap(dev->parent, NULL);
	if (!h->map)
		return -ENODEV;
	rc = device_property_read_u32(dev, "reg", &h->base);
	if (rc)
		return rc;
	h->vmax_mv = 2700;
	device_property_read_u32(dev, "qcom,vmax-mv", &h->vmax_mv);
	device_property_read_u32(dev, "qcom,wave-play-rate-us", &period);
	h->vmax_mv = clamp(h->vmax_mv, 116u, 3000u);

	rc = regmap_read(h->map, h->base + HAP_ACT_TYPE, &act) ?:
	     regmap_read(h->map, h->base + HAP_SEL, &sel) ?:
	     regmap_read(h->map, h->base + HAP_VMAX, &vmax) ?:
	     regmap_read(h->map, h->base + HAP_ILIM, &ilim);
	if (rc)
		return rc;
	dev_info(dev, "bootloader setup: act %02x sel %02x vmax %02x ilim %02x\n", act, sel, vmax, ilim);

	rc = haptics_set(h, false) ?:
	     regmap_update_bits(h->map, h->base + HAP_ACT_TYPE, HAP_ACT_ERM,
				period ? 0 : HAP_ACT_ERM) ?:
	     regmap_update_bits(h->map, h->base + HAP_SEL, HAP_SEL_SOURCE, 0) ?:
	     regmap_update_bits(h->map, h->base + HAP_VMAX, HAP_VMAX_MASK,
				FIELD_PREP(HAP_VMAX_MASK, h->vmax_mv / HAP_VMAX_STEP_MV)) ?:
	     regmap_update_bits(h->map, h->base + HAP_ILIM, HAP_ILIM_800MA, HAP_ILIM_800MA);
	if (!rc && period) {
		period = clamp(period / HAP_RATE_STEP_US, 1u, 0xfffu);
		rc = regmap_update_bits(h->map, h->base + HAP_WAV_SHAPE, HAP_WAV_SQUARE, HAP_WAV_SQUARE) ?:
		     regmap_update_bits(h->map, h->base + HAP_AUTO_RES, HAP_AUTO_RES_MODE, 0) ?:
		     regmap_write(h->map, h->base + HAP_RATE_CFG1, period & 0xff) ?:
		     regmap_update_bits(h->map, h->base + HAP_RATE_CFG2, 0xf, period >> 8);
	}
	if (rc)
		return rc;

	INIT_WORK(&h->work, haptics_work);
	input->name = "pmi8994-haptics";
	input->close = haptics_close;
	input_set_drvdata(input, h);
	input_set_capability(input, EV_FF, FF_RUMBLE);
	rc = input_ff_create_memless(input, NULL, haptics_play);
	return rc ?: input_register_device(input);
}

static const struct of_device_id haptics_of_match[] = {
	{ .compatible = "oneplus,pmi8994-haptics" },
	{ }
};
MODULE_DEVICE_TABLE(of, haptics_of_match);

static struct platform_driver haptics_driver = {
	.probe = haptics_probe,
	.driver = { .name = "pmi8994-haptics", .of_match_table = haptics_of_match },
};
module_platform_driver(haptics_driver);
MODULE_DESCRIPTION("PMI8994 vibration motor");
MODULE_LICENSE("GPL");
