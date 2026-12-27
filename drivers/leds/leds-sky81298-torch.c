// SPDX-License-Identifier: GPL-2.0
/*
 * Flashlight (movie mode only) on the Skyworks SKY81298 camera flash chip.
 * Registers and values are from the stock libflash_sky81298.so. The current of
 * the two rear LEDs is one hex digit each in MOVIE_CURRENT; stock uses 1.
 */
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/leds.h>
#include <linux/module.h>

#define MOVIE_CURRENT	0x02
#define CONTROL		0x08
#define CONTROL_MOVIE	0x05	/* outputs 1 and 2; 0x0a would be the full flash */
#define TORCH_LEVELS	4

struct torch {
	struct led_classdev led;
	struct i2c_client *client;
	struct gpio_desc *enable;
};

static int torch_set(struct led_classdev *led, enum led_brightness b)
{
	struct torch *t = container_of(led, struct torch, led);
	static const u8 init[][2] = {
		{ 0x00, 0x43 }, { 0x01, 0x43 }, { 0x05, 0x11 }, { 0x06, 0x11 }, { 0x07, 0x00 },
	};
	int i, rc = 0;

	if (!b) {
		if (gpiod_get_value_cansleep(t->enable))
			rc = i2c_smbus_write_byte_data(t->client, CONTROL, 0);
		gpiod_set_value_cansleep(t->enable, 0);
		return rc;
	}
	gpiod_set_value_cansleep(t->enable, 1);
	usleep_range(1000, 2000);
	for (i = 0; i < ARRAY_SIZE(init) && !rc; i++)
		rc = i2c_smbus_write_byte_data(t->client, init[i][0], init[i][1]);
	if (!rc)
		rc = i2c_smbus_write_byte_data(t->client, MOVIE_CURRENT, b * 0x11);
	if (!rc)
		rc = i2c_smbus_write_byte_data(t->client, CONTROL, CONTROL_MOVIE);
	if (rc)
		gpiod_set_value_cansleep(t->enable, 0);
	return rc;
}

static int torch_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct torch *t = devm_kzalloc(dev, sizeof(*t), GFP_KERNEL);
	int rc;

	if (!t)
		return -ENOMEM;
	t->client = client;
	t->enable = devm_gpiod_get(dev, "enable", GPIOD_OUT_HIGH);
	if (IS_ERR(t->enable))
		return dev_err_probe(dev, PTR_ERR(t->enable), "no enable gpio\n");
	usleep_range(1000, 2000);
	rc = i2c_smbus_write_byte_data(client, CONTROL, 0);
	gpiod_set_value_cansleep(t->enable, 0);
	if (rc)
		return dev_err_probe(dev, rc, "flash chip does not answer\n");
	t->led.name = "white:torch";
	t->led.max_brightness = TORCH_LEVELS;
	t->led.brightness_set_blocking = torch_set;
	return devm_led_classdev_register(dev, &t->led);
}

static const struct of_device_id torch_match[] = { { .compatible = "skyworks,sky81298" }, { } };
MODULE_DEVICE_TABLE(of, torch_match);
static struct i2c_driver torch_driver = {
	.driver = { .name = "sky81298-torch", .of_match_table = torch_match },
	.probe = torch_probe,
};
module_i2c_driver(torch_driver);
MODULE_DESCRIPTION("SKY81298 flashlight");
MODULE_LICENSE("GPL");
