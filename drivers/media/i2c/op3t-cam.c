// SPDX-License-Identifier: GPL-2.0
/*
 * Sony IMX298 (rear) and Samsung S5K3P8SP (front) sensors of the OnePlus 3T.
 *
 * Register tables, power-up order and supply voltages are those of the stock
 * camera libraries. Raw 10 bit Bayer over four CSI-2 lanes, 24 MHz clock.
 */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/firmware.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <media/v4l2-cci.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fwnode.h>

#include "op3t-cam-tables.h"
#include "imx318-tables.h"

#define REG_MODE_SELECT	CCI_REG8(0x0100)
#define REG_EXPOSURE	CCI_REG16(0x0202)
#define REG_GAIN	CCI_REG16(0x0204)
#define REG_VTS		CCI_REG16(0x0340)
#define REG_PATTERN	CCI_REG16(0x0600)
#define MAX_SUPPLIES	6
#define VTS_MAX		0xfff0

struct cam_mode {
	u32 width, height, hts, vts;
	u64 pixel_rate;
	u32 link_freq;		/* index into the chip's menu */
	const struct cci_reg_sequence *regs;
	unsigned int num_regs;
};

struct cam_chip {
	const char *name;
	u32 id_reg, id, code;
	const char *supplies[MAX_SUPPLIES];	/* in power-up order */
	const s64 *link_freqs;
	unsigned int num_link_freqs;
	const struct cci_reg_sequence *init;
	unsigned int num_init;
	const struct cam_mode *modes;
	unsigned int num_modes;
	u32 gain_min, gain_max, gain_def, exp_margin;
	const char *lens_fw;	/* program of the BU63165 lens driver */
};

struct cam {
	struct device *dev;
	struct regmap *map;
	const struct cam_chip *chip;
	const struct cam_mode *mode;
	struct clk *mclk;
	struct gpio_desc *reset, *vaf;
	struct regulator *reg[MAX_SUPPLIES];
	struct v4l2_subdev sd;
	struct media_pad pad;
	struct v4l2_ctrl_handler ctrls;
	struct v4l2_ctrl *link_freq, *pixel_rate, *hblank, *vblank, *exposure;
	struct i2c_client *lens;
	const u8 *lens_prog;
	size_t lens_prog_len;
	bool lens_ready;
};

#define to_cam(_sd) container_of_const(_sd, struct cam, sd)
#define MODE(w, h, ht, vt, rate, lf, tab) { .width = w, .height = h, .hts = ht, .vts = vt, \
	.pixel_rate = rate, .link_freq = lf, .regs = tab, .num_regs = ARRAY_SIZE(tab) }

static const s64 imx298_link_freqs[] = { 375000000, 738000000 };
static const struct cam_mode imx298_modes[] = {
	MODE(2328, 1748, 5536, 1802, 300000000, 0, imx298_2328x1748),
	MODE(4656, 3496, 5536, 3554, 590400000, 1, imx298_4656x3496),
};
static const struct cam_chip imx298 = {
	.name = "imx298", .id_reg = CCI_REG16(0x0016), .id = 0x0298,
	.code = MEDIA_BUS_FMT_SRGGB10_1X10,
	.supplies = { "vana", "vdig", "vio", "vaf" },
	.link_freqs = imx298_link_freqs, .num_link_freqs = ARRAY_SIZE(imx298_link_freqs),
	.init = imx298_init, .num_init = ARRAY_SIZE(imx298_init),
	.modes = imx298_modes, .num_modes = ARRAY_SIZE(imx298_modes),
	.lens_fw = "op3t-bu63165.bin",
	.gain_min = 0, .gain_max = 448, .gain_def = 256, .exp_margin = 10,	/* gain 512 / (512 - x) */
};

/* 19.2 MHz clock; four pixels per clock of the 199.68 MHz pixel PLL */
static const s64 imx318_link_freqs[] = { 998400000 };
static const struct cam_mode imx318_modes[] = {
	MODE(2744, 2056, 12648, 2104, 798720000, 0, imx318_2744x2056),
	MODE(5488, 4112, 8160, 4160, 798720000, 0, imx318_5488x4112),
};
static const struct cam_chip imx318 = {
	.name = "imx318", .id_reg = CCI_REG16(0x0016), .id = 0x0318,
	.code = MEDIA_BUS_FMT_SRGGB10_1X10,
	.supplies = { "vcustom1", "vcustom2", "vana", "vdig", "vio", "vaf" },	/* stock order, then 50 ms */
	.link_freqs = imx318_link_freqs, .num_link_freqs = ARRAY_SIZE(imx318_link_freqs),
	.init = imx318_init, .num_init = ARRAY_SIZE(imx318_init),
	.modes = imx318_modes, .num_modes = ARRAY_SIZE(imx318_modes),
	.gain_min = 0, .gain_max = 448, .gain_def = 256, .exp_margin = 20,
};

static const s64 s5k3p8_link_freqs[] = { 366000000, 678000000 };
static const struct cam_mode s5k3p8_modes[] = {
	MODE(2304, 1728, 5120, 3643, 560000000, 0, s5k3p8_2304x1728),
	MODE(4608, 3456, 5120, 3643, 560000000, 1, s5k3p8_4608x3456),
};
static const struct cam_chip s5k3p8 = {
	.name = "s5k3p8sp", .id_reg = CCI_REG16(0x0000), .id = 0x3108,
	.code = MEDIA_BUS_FMT_SGRBG10_1X10,
	.supplies = { "vana", "vio", "vdig" },
	.link_freqs = s5k3p8_link_freqs, .num_link_freqs = ARRAY_SIZE(s5k3p8_link_freqs),
	.modes = s5k3p8_modes, .num_modes = ARRAY_SIZE(s5k3p8_modes),
	.gain_min = 32, .gain_max = 512, .gain_def = 64, .exp_margin = 8,	/* gain x / 32 */
};

#define LENS_ADDR	0x0e
#define LENS_MAX	1023

static int lens_send(struct cam *cam, const u8 *buf, int len)
{
	int ret = i2c_master_send(cam->lens, buf, len);

	return ret == len ? 0 : ret < 0 ? ret : -EIO;
}

static int lens_status(struct cam *cam)
{
	u8 reg[2] = { 0x82, 0x00 }, val[2];
	struct i2c_msg msg[2] = {
		{ .addr = LENS_ADDR, .len = 2, .buf = reg },
		{ .addr = LENS_ADDR, .flags = I2C_M_RD, .len = 2, .buf = val },
	};
	int ret = i2c_transfer(cam->lens->adapter, msg, 2);

	return ret == 2 ? val[0] << 8 | val[1] : ret < 0 ? ret : -EIO;
}

/* The chip forgets its program when the camera is powered off */
static int lens_start(struct cam *cam)
{
	const u8 *p = cam->lens_prog, *end = p + cam->lens_prog_len;
	int ret;

	if (cam->lens_ready)
		return 0;
	ret = lens_status(cam);
	if (ret != 0x0735) {
		dev_warn(cam->dev, "lens chip not ready: %#x\n", ret);
		return -EIO;
	}
	for (; p < end; p += *p + 1) {
		ret = lens_send(cam, p + 1, *p);
		if (ret)
			return ret;
	}
	ret = lens_status(cam);
	if (ret != 0x0a75 && ret != 0x0e75) {
		dev_warn(cam->dev, "lens chip did not start: %#x\n", ret);
		return -EIO;
	}
	cam->lens_ready = true;
	return 0;
}

static int lens_move(struct cam *cam, u16 pos)
{
	u8 buf[5] = { 0xf0, 0x90, 0x00, pos >> 8, pos & 0xff };

	return lens_send(cam, buf, sizeof(buf));
}

/* Without the lens program the camera still works, with a fixed focus */
static int lens_probe(struct cam *cam, struct i2c_client *client)
{
	const struct firmware *fw;
	size_t i;
	int ret;

	if (!cam->chip->lens_fw)
		return 0;
	ret = request_firmware(&fw, cam->chip->lens_fw, cam->dev);
	if (ret) {
		dev_warn(cam->dev, "no lens program, focus is fixed\n");
		return 0;
	}
	for (i = 0; i < fw->size && fw->data[i]; i += fw->data[i] + 1)
		;
	if (i == fw->size && i)
		cam->lens_prog = devm_kmemdup(cam->dev, fw->data, fw->size, GFP_KERNEL);
	cam->lens_prog_len = fw->size;
	release_firmware(fw);
	if (!cam->lens_prog)
		return dev_err_probe(cam->dev, -EINVAL, "bad lens program\n");
	cam->lens = devm_i2c_new_dummy_device(cam->dev, client->adapter, LENS_ADDR);
	return PTR_ERR_OR_ZERO(cam->lens);
}

static int cam_power_off(struct device *dev)
{
	struct cam *cam = to_cam(dev_get_drvdata(dev));
	int i;

	cam->lens_ready = false;
	gpiod_set_value_cansleep(cam->reset, 1);
	clk_disable_unprepare(cam->mclk);
	gpiod_set_value_cansleep(cam->vaf, 0);
	for (i = MAX_SUPPLIES - 1; i >= 0; i--)
		if (cam->reg[i])
			regulator_disable(cam->reg[i]);
	return 0;
}

static int cam_power_on(struct device *dev)
{
	struct cam *cam = to_cam(dev_get_drvdata(dev));
	int i, ret;

	gpiod_set_value_cansleep(cam->reset, 1);
	usleep_range(2000, 3000);
	for (i = 0; i < MAX_SUPPLIES && cam->reg[i]; i++) {
		ret = regulator_enable(cam->reg[i]);
		if (ret)
			goto off;
		usleep_range(2000, 3000);
	}
	gpiod_set_value_cansleep(cam->vaf, 1);
	usleep_range(50000, 52000);
	ret = clk_prepare_enable(cam->mclk);
	if (ret) {
		gpiod_set_value_cansleep(cam->vaf, 0);
		goto off;
	}
	usleep_range(2000, 3000);
	gpiod_set_value_cansleep(cam->reset, 0);
	usleep_range(18000, 20000);
	return 0;
off:
	while (i--)
		regulator_disable(cam->reg[i]);
	return ret;
}

static int cam_set_ctrl(struct v4l2_ctrl *ctrl)
{
	struct cam *cam = container_of(ctrl->handler, struct cam, ctrls);
	int ret = 0;

	if (ctrl->id == V4L2_CID_VBLANK) {
		s64 max = cam->mode->height + ctrl->val - cam->chip->exp_margin;

		ret = __v4l2_ctrl_modify_range(cam->exposure, cam->exposure->minimum, max, 1,
					       min_t(s64, cam->exposure->default_value, max));
		if (ret)
			return ret;
	}
	if (!pm_runtime_get_if_active(cam->dev))
		return 0;
	switch (ctrl->id) {
	case V4L2_CID_VBLANK:
		cci_write(cam->map, REG_VTS, cam->mode->height + ctrl->val, &ret);
		break;
	case V4L2_CID_EXPOSURE:
		cci_write(cam->map, REG_EXPOSURE, ctrl->val, &ret);
		break;
	case V4L2_CID_ANALOGUE_GAIN:
		cci_write(cam->map, REG_GAIN, ctrl->val, &ret);
		break;
	case V4L2_CID_FOCUS_ABSOLUTE:
		if (cam->lens_ready)
			ret = lens_move(cam, ctrl->val);
		break;
	case V4L2_CID_TEST_PATTERN:
		cci_write(cam->map, REG_PATTERN, ctrl->val, &ret);
		break;
	}
	pm_runtime_put(cam->dev);
	return ret;
}

static const struct v4l2_ctrl_ops cam_ctrl_ops = { .s_ctrl = cam_set_ctrl };
static const char * const cam_patterns[] = { "Disabled", "Solid", "Colour bars", "Fading bars", "PN9" };

static int cam_init_ctrls(struct cam *cam)
{
	const struct cam_chip *c = cam->chip;
	const struct cam_mode *m = cam->mode;
	struct v4l2_ctrl_handler *h = &cam->ctrls;
	u32 vb = m->vts - m->height, hb = m->hts - m->width;
	struct v4l2_fwnode_device_properties props;
	int ret;

	v4l2_ctrl_handler_init(h, 11);
	cam->link_freq = v4l2_ctrl_new_int_menu(h, NULL, V4L2_CID_LINK_FREQ, c->num_link_freqs - 1,
						m->link_freq, c->link_freqs);
	if (cam->link_freq)
		cam->link_freq->flags |= V4L2_CTRL_FLAG_READ_ONLY;
	cam->pixel_rate = v4l2_ctrl_new_std(h, NULL, V4L2_CID_PIXEL_RATE, 1, 1000000000, 1, m->pixel_rate);
	cam->hblank = v4l2_ctrl_new_std(h, NULL, V4L2_CID_HBLANK, hb, hb, 1, hb);
	if (cam->hblank)
		cam->hblank->flags |= V4L2_CTRL_FLAG_READ_ONLY;
	cam->exposure = v4l2_ctrl_new_std(h, &cam_ctrl_ops, V4L2_CID_EXPOSURE, 4, m->vts - c->exp_margin,
					  1, m->vts - c->exp_margin);
	cam->vblank = v4l2_ctrl_new_std(h, &cam_ctrl_ops, V4L2_CID_VBLANK, vb, VTS_MAX - m->height, 1, vb);
	v4l2_ctrl_new_std(h, &cam_ctrl_ops, V4L2_CID_ANALOGUE_GAIN, c->gain_min, c->gain_max, 1, c->gain_def);
	v4l2_ctrl_new_std_menu_items(h, &cam_ctrl_ops, V4L2_CID_TEST_PATTERN,
				     ARRAY_SIZE(cam_patterns) - 1, 0, 0, cam_patterns);
	if (cam->lens)
		v4l2_ctrl_new_std(h, &cam_ctrl_ops, V4L2_CID_FOCUS_ABSOLUTE, 0, LENS_MAX, 1, 300);
	ret = v4l2_fwnode_device_parse(cam->dev, &props);
	if (!ret)
		ret = v4l2_ctrl_new_fwnode_properties(h, &cam_ctrl_ops, &props);
	if (h->error || ret) {
		ret = h->error ?: ret;
		v4l2_ctrl_handler_free(h);
		return ret;
	}
	cam->sd.ctrl_handler = h;
	return 0;
}

static int cam_enable_streams(struct v4l2_subdev *sd, struct v4l2_subdev_state *state, u32 pad, u64 mask)
{
	struct cam *cam = to_cam(sd);
	int ret = pm_runtime_resume_and_get(cam->dev);

	if (ret)
		return ret;
	if (cam->chip->init)
		cci_multi_reg_write(cam->map, cam->chip->init, cam->chip->num_init, &ret);
	cci_multi_reg_write(cam->map, cam->mode->regs, cam->mode->num_regs, &ret);
	if (!ret && cam->lens && lens_start(cam))
		dev_warn(cam->dev, "no focus this time\n");
	if (!ret)
		ret = __v4l2_ctrl_handler_setup(cam->sd.ctrl_handler);
	cci_write(cam->map, REG_MODE_SELECT, 1, &ret);
	if (ret) {
		dev_err(cam->dev, "failed to start: %d\n", ret);
		pm_runtime_put_autosuspend(cam->dev);
	}
	return ret;
}

static int cam_disable_streams(struct v4l2_subdev *sd, struct v4l2_subdev_state *state, u32 pad, u64 mask)
{
	struct cam *cam = to_cam(sd);
	int ret = cci_write(cam->map, REG_MODE_SELECT, 0, NULL);

	pm_runtime_put_autosuspend(cam->dev);
	return ret;
}

static int cam_set_fmt(struct v4l2_subdev *sd, const struct v4l2_subdev_client_info *ci,
		       struct v4l2_subdev_state *state, struct v4l2_subdev_format *fmt)
{
	struct cam *cam = to_cam(sd);
	const struct cam_chip *c = cam->chip;
	const struct cam_mode *m = v4l2_find_nearest_size(c->modes, c->num_modes, width, height,
							  fmt->format.width, fmt->format.height);

	fmt->format.code = c->code;
	fmt->format.width = m->width;
	fmt->format.height = m->height;
	fmt->format.field = V4L2_FIELD_NONE;
	fmt->format.colorspace = V4L2_COLORSPACE_RAW;
	fmt->format.ycbcr_enc = V4L2_YCBCR_ENC_DEFAULT;
	fmt->format.quantization = V4L2_QUANTIZATION_FULL_RANGE;
	fmt->format.xfer_func = V4L2_XFER_FUNC_NONE;
	*v4l2_subdev_state_get_format(state, 0) = fmt->format;

	if (fmt->which == V4L2_SUBDEV_FORMAT_ACTIVE && cam->mode != m) {
		u32 vb = m->vts - m->height, hb = m->hts - m->width;

		cam->mode = m;
		__v4l2_ctrl_s_ctrl(cam->link_freq, m->link_freq);
		__v4l2_ctrl_s_ctrl_int64(cam->pixel_rate, m->pixel_rate);
		__v4l2_ctrl_modify_range(cam->hblank, hb, hb, 1, hb);
		__v4l2_ctrl_modify_range(cam->vblank, vb, VTS_MAX - m->height, 1, vb);
		__v4l2_ctrl_s_ctrl(cam->vblank, vb);
		__v4l2_ctrl_modify_range(cam->exposure, 4, m->vts - c->exp_margin, 1, m->vts - c->exp_margin);
		return cam->ctrls.error;
	}
	return 0;
}

static int cam_init_state(struct v4l2_subdev *sd, struct v4l2_subdev_state *state)
{
	struct cam *cam = to_cam(sd);
	struct v4l2_subdev_format fmt = {
		.which = V4L2_SUBDEV_FORMAT_TRY,
		.format = { .width = cam->mode->width, .height = cam->mode->height },
	};

	return cam_set_fmt(sd, NULL, state, &fmt);
}

static int cam_enum_code(struct v4l2_subdev *sd, struct v4l2_subdev_state *state,
			 struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index)
		return -EINVAL;
	code->code = to_cam(sd)->chip->code;
	return 0;
}

static int cam_enum_size(struct v4l2_subdev *sd, struct v4l2_subdev_state *state,
			 struct v4l2_subdev_frame_size_enum *fse)
{
	const struct cam_chip *c = to_cam(sd)->chip;

	if (fse->index >= c->num_modes || fse->code != c->code)
		return -EINVAL;
	fse->min_width = fse->max_width = c->modes[fse->index].width;
	fse->min_height = fse->max_height = c->modes[fse->index].height;
	return 0;
}

static const struct v4l2_subdev_video_ops cam_video_ops = { .s_stream = v4l2_subdev_s_stream_helper };
static const struct v4l2_subdev_pad_ops cam_pad_ops = {
	.set_fmt = cam_set_fmt,
	.get_fmt = v4l2_subdev_get_fmt,
	.enum_mbus_code = cam_enum_code,
	.enum_frame_size = cam_enum_size,
	.enable_streams = cam_enable_streams,
	.disable_streams = cam_disable_streams,
};
static const struct v4l2_subdev_ops cam_subdev_ops = { .video = &cam_video_ops, .pad = &cam_pad_ops };
static const struct v4l2_subdev_internal_ops cam_internal_ops = { .init_state = cam_init_state };
static const struct media_entity_operations cam_entity_ops = { .link_validate = v4l2_subdev_link_validate };

static int cam_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct cam *cam;
	u64 id = 0;
	int i, ret;

	cam = devm_kzalloc_obj(dev, *cam);
	if (!cam)
		return -ENOMEM;
	cam->dev = dev;
	cam->chip = of_device_get_match_data(dev);
	cam->mode = &cam->chip->modes[0];
	v4l2_i2c_subdev_init(&cam->sd, client, &cam_subdev_ops);

	cam->map = devm_cci_regmap_init_i2c(client, 16);
	if (IS_ERR(cam->map))
		return PTR_ERR(cam->map);
	cam->mclk = devm_v4l2_sensor_clk_get(dev, NULL);
	if (IS_ERR(cam->mclk))
		return dev_err_probe(dev, PTR_ERR(cam->mclk), "no clock\n");
	cam->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(cam->reset))
		return dev_err_probe(dev, PTR_ERR(cam->reset), "no reset gpio\n");
	cam->vaf = devm_gpiod_get_optional(dev, "vaf", GPIOD_OUT_LOW);
	if (IS_ERR(cam->vaf))
		return dev_err_probe(dev, PTR_ERR(cam->vaf), "vaf gpio\n");
	for (i = 0; i < MAX_SUPPLIES && cam->chip->supplies[i]; i++) {
		cam->reg[i] = devm_regulator_get(dev, cam->chip->supplies[i]);
		if (IS_ERR(cam->reg[i]))
			return dev_err_probe(dev, PTR_ERR(cam->reg[i]), "supply %s\n", cam->chip->supplies[i]);
	}

	ret = lens_probe(cam, client);
	if (ret)
		return ret;
	ret = cam_power_on(dev);
	if (ret)
		return dev_err_probe(dev, ret, "power on\n");
	ret = cci_read(cam->map, cam->chip->id_reg, &id, NULL);
	if (ret || id != cam->chip->id) {
		ret = dev_err_probe(dev, ret ?: -ENODEV, "%s not found, id %#llx\n", cam->chip->name, id);
		goto off;
	}
	dev_info(dev, "%s found\n", cam->chip->name);

	ret = cam_init_ctrls(cam);
	if (ret)
		goto off;
	cam->sd.state_lock = cam->ctrls.lock;
	cam->sd.internal_ops = &cam_internal_ops;
	cam->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	cam->sd.entity.ops = &cam_entity_ops;
	cam->sd.entity.function = MEDIA_ENT_F_CAM_SENSOR;
	cam->pad.flags = MEDIA_PAD_FL_SOURCE;
	ret = media_entity_pads_init(&cam->sd.entity, 1, &cam->pad);
	if (ret)
		goto ctrls;
	ret = v4l2_subdev_init_finalize(&cam->sd);
	if (ret)
		goto entity;
	pm_runtime_set_active(dev);
	pm_runtime_enable(dev);
	ret = v4l2_async_register_subdev_sensor(&cam->sd);
	if (ret)
		goto subdev;
	pm_runtime_set_autosuspend_delay(dev, 1000);
	pm_runtime_use_autosuspend(dev);
	pm_runtime_idle(dev);
	return 0;
subdev:
	v4l2_subdev_cleanup(&cam->sd);
	pm_runtime_disable(dev);
	pm_runtime_set_suspended(dev);
entity:
	media_entity_cleanup(&cam->sd.entity);
ctrls:
	v4l2_ctrl_handler_free(&cam->ctrls);
off:
	cam_power_off(dev);
	return ret;
}

static void cam_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct cam *cam = to_cam(sd);

	v4l2_async_unregister_subdev(sd);
	v4l2_subdev_cleanup(sd);
	media_entity_cleanup(&sd->entity);
	v4l2_ctrl_handler_free(&cam->ctrls);
	pm_runtime_disable(cam->dev);
	if (!pm_runtime_status_suspended(cam->dev)) {
		cam_power_off(cam->dev);
		pm_runtime_set_suspended(cam->dev);
	}
}

static const struct dev_pm_ops cam_pm_ops = { SET_RUNTIME_PM_OPS(cam_power_off, cam_power_on, NULL) };
static const struct of_device_id cam_of_match[] = {
	{ .compatible = "sony,imx298", .data = &imx298 },
	{ .compatible = "sony,imx318", .data = &imx318 },
	{ .compatible = "samsung,s5k3p8sp", .data = &s5k3p8 },
	{ }
};
MODULE_DEVICE_TABLE(of, cam_of_match);

static struct i2c_driver cam_driver = {
	.driver = { .name = "op3t-cam", .pm = &cam_pm_ops, .of_match_table = cam_of_match },
	.probe = cam_probe,
	.remove = cam_remove,
};
module_i2c_driver(cam_driver);
MODULE_DESCRIPTION("OnePlus 3T camera sensors");
MODULE_LICENSE("GPL");
