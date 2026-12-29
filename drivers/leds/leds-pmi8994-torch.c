// SPDX-License-Identifier: GPL-2.0
/*
 * Flashlight (torch mode only) on the PMI8994/PMI8996 flash module.
 * Register use is from the stock leds-qpnp-flash.c. Brightness 1-15 is
 * 13-200 mA in each of the two LEDs; stock's default is 48 mA.
 */
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>

#define SUBTYPE		0x05	/* 1: two LEDs */
#define MAX_CURRENT	0x41
#define LED0_CURRENT	0x42
#define LED1_CURRENT	0x43
#define CLAMP_CURRENT	0x44
#define MODULE_ENABLE	0x46
#define STROBE_CTRL	0x47
#define TMR_CTRL	0x48
#define HEADROOM	0x4a
#define STARTUP_DELAY	0x4b
#define VREG_OK_FORCE	0x4f
#define UNLOCK		0xd0
#define TORCH		0xe4
#define TORCH_LEVELS	15

struct torch {
	struct led_classdev led;
	struct regmap *map;
	u32 base;
};

static int torch_set(struct led_classdev *led, enum led_brightness b)
{
	struct torch *t = container_of(led, struct torch, led);
	const struct reg_field_write { u8 reg, mask, val; } on[] = {
		{ UNLOCK, 0xff, 0xa5 }, { TORCH, 0x03, 0x00 },
		{ LED0_CURRENT, 0x7f, b }, { LED1_CURRENT, 0x7f, b },
		{ MAX_CURRENT, 0x7f, TORCH_LEVELS }, { MODULE_ENABLE, 0xe0, 0x80 },
		{ STROBE_CTRL, 0xc0, 0xc0 },
	}, off[] = {
		{ STROBE_CTRL, 0xc0, 0x00 }, { UNLOCK, 0xff, 0xa5 }, { TORCH, 0x03, 0x03 },
		{ MODULE_ENABLE, 0xe0, 0x60 }, { LED0_CURRENT, 0x7f, 0 }, { LED1_CURRENT, 0x7f, 0 },
	}, *s = b ? on : off;
	int i, rc = 0, n = b ? ARRAY_SIZE(on) : ARRAY_SIZE(off);

	for (i = 0; i < n && !rc; i++)
		rc = regmap_write_bits(t->map, t->base + s[i].reg, s[i].mask, s[i].val);
	return rc;
}

static int torch_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct torch *t = devm_kzalloc(dev, sizeof(*t), GFP_KERNEL);
	unsigned int sub;
	int rc;

	if (!t)
		return -ENOMEM;
	t->map = dev_get_regmap(dev->parent, NULL);
	if (!t->map)
		return -ENODEV;
	rc = of_property_read_u32(dev->of_node, "reg", &t->base);
	if (!rc)
		rc = regmap_read(t->map, t->base + SUBTYPE, &sub);
	if (rc)
		return rc;
	if (sub != 1)
		return dev_err_probe(dev, -ENODEV, "unexpected flash module %#x\n", sub);
	/* As stock: safety timer mode off, 500 mV headroom, 128 us delay, 200 mA clamp */
	regmap_write_bits(t->map, t->base + TMR_CTRL, 0x03, 0x00);
	regmap_write_bits(t->map, t->base + HEADROOM, 0x03, 0x03);
	regmap_write_bits(t->map, t->base + STARTUP_DELAY, 0x03, 0x03);
	regmap_write_bits(t->map, t->base + CLAMP_CURRENT, 0x7f, 200 * 0x4f / 1000);
	regmap_write_bits(t->map, t->base + VREG_OK_FORCE, 0xc0, 0x40);
	rc = torch_set(&t->led, 0);
	if (rc)
		return rc;
	t->led.name = "white:torch";
	t->led.max_brightness = TORCH_LEVELS;
	t->led.brightness_set_blocking = torch_set;
	return devm_led_classdev_register(dev, &t->led);
}

static const struct of_device_id torch_match[] = { { .compatible = "qcom,pmi8994-torch" }, { } };
MODULE_DEVICE_TABLE(of, torch_match);
static struct platform_driver torch_driver = {
	.driver = { .name = "pmi8994-torch", .of_match_table = torch_match },
	.probe = torch_probe,
};
module_platform_driver(torch_driver);
MODULE_DESCRIPTION("PMI8994 flashlight");
MODULE_LICENSE("GPL");
