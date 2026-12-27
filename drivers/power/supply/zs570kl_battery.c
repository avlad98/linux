// SPDX-License-Identifier: GPL-2.0
/*
 * ZenFone 3 Deluxe (ZS570KL) battery: PMI8996 fuel gauge readings and an SMBCHG charge limiter.
 *
 * Gauge access follows qpnp-fg.c (interleaved SRAM reads, gauge revision 3). The charger part
 * is based on the OnePlus 3T limiter. The battery is held between start_pct and limit_pct:
 * above, USB input is suspended until it has drained; inside, charging is off and USB runs
 * the phone; below, it charges. The float voltage is a hardware backstop.
 * With control=0 no charger register is written.
 */
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/power_supply.h>
#include <linux/reboot.h>
#include <linux/regmap.h>
#include <linux/spmi.h>
#include <linux/workqueue.h>

#define FV_CFG		0x10f4	/* float voltage, 3600 mV + 20 mV * (val - 5) */
#define FV_MASK		0x3f
#define CHGR_CFG2	0x10fc
#define CFG2_EN_SRC	BIT(7)	/* 0: enabled by CMD_CHG */
#define CFG2_EN_POL	BIT(6)
#define CFG2_NO_RECHG	BIT(2)
#define CMD_CHG		0x1242
#define CMD_CHG_OFF	BIT(1)
#define USB_RT_STS	0x1310
#define USB_SRC_DET	BIT(2)
#define USB_UV		BIT(0)	/* input voltage too low */
#define CMD_IL		0x1340
#define USB_SUSPEND	BIT(4)
#define USB_HC_MODE	BIT(0)	/* follow IL_CFG */
#define USB_500MA	BIT(1)	/* 100 mA if clear, without USB_HC_MODE */
#define IL_CFG		0x13f2
#define IL_MASK		0x1f
#define IL_2000MA	20
#define AICL_CFG	0x13f3
#define AICL_EN		BIT(2)	/* back off when the charger's voltage sags */
#define IDEV_STS	0x1608
#define IDEV_WALL	(BIT(5) | BIT(6))	/* "other" or dedicated charger, not a computer */
#define SEC_ACCESS	0xd0	/* write 0xa5 here before each protected register */

#define PON_TRIGGER_EN	0x0880	/* what may switch the phone on */
#define PON_KPDPWR	BIT(7)	/* power button; never disable this one */
#define PON_USB_DC_CHG	(BIT(4) | BIT(3))	/* PMI8996: a connected charger */
#define PON_PON1	BIT(5)	/* PM8994: PMI8996 passing the charger on. Leave it alone on the PMI8996. */

#define FG_SOC		0x4009	/* two copies, 0-255 */
#define FG_REV_MAJOR	0x4401
#define FG_CFG		0x4450
#define FG_RIF_REQ	BIT(7)
#define FG_IACS_SLCT	BIT(5)
#define FG_CTL		0x4451
#define FG_IMA_CFG	0x4452
#define FG_IACS_CLR	BIT(2)
#define FG_OPR_STS	0x4454
#define FG_IACS_RDY	BIT(1)
#define FG_EXP_STS	0x4455
#define FG_EXP_ERR	(BIT(0) | BIT(1) | BIT(3) | BIT(4) | BIT(5) | BIT(6) | BIT(7))
#define FG_BEAT		0x4457
#define FG_ADDR		0x4461
#define FG_WR		0x4463
#define FG_RD		0x4467

#define LIMIT_MIN_MV	3700
#define LIMIT_MAX_MV	4300
#define DRAIN_FLOOR_MV	3650	/* below this always charge, whatever the gauge says */
#define DRAIN_START_PCT	2	/* drain when this far above the limit */
#define POLL_MS		10000

static bool control = true;
module_param(control, bool, 0444);
MODULE_PARM_DESC(control, "Limit charging (0: only read)");
static unsigned int limit_mv = 3920;
module_param(limit_mv, uint, 0444);
MODULE_PARM_DESC(limit_mv, "Float voltage backstop in mV, 3700-4300");
static int limit_pct = 50;
module_param(limit_pct, int, 0444);
MODULE_PARM_DESC(limit_pct, "Stop charging at this percentage, 20-100");
static int start_pct = 45;
module_param(start_pct, int, 0444);
MODULE_PARM_DESC(start_pct, "Start charging below this percentage");

static bool stay_off = true;
module_param(stay_off, bool, 0644);
MODULE_PARM_DESC(stay_off, "After power off, a connected charger does not switch the phone on again");

static struct {
	struct regmap *map, *pm;	/* PMI8996, PM8994 */
	struct spmi_device *pmdev;
	struct spmi_device *sdev;
	struct power_supply *bat, *psy;
	struct delayed_work work;
	struct mutex lock;	/* charger policy */
	struct mutex fg_lock;	/* gauge SRAM window */
	int behaviour;
	bool draining;
	bool charging;
} chg;

static int fg_ready(void)
{
	unsigned int v;
	int rc;

	usleep_range(30, 35);
	rc = regmap_read_poll_timeout(chg.map, FG_OPR_STS, v, v & FG_IACS_RDY, 2000, 100000);
	if (rc)
		return rc;
	rc = regmap_read(chg.map, FG_EXP_STS, &v);
	return rc ?: (v & FG_EXP_ERR) ? -EAGAIN : 0;
}

static void fg_clear(void)
{
	unsigned int v;

	regmap_update_bits(chg.map, FG_IMA_CFG, FG_IACS_CLR, FG_IACS_CLR);
	regmap_write(chg.map, FG_ADDR + 1, 4);
	regmap_write(chg.map, FG_WR + 3, 0);
	regmap_read(chg.map, FG_RD + 3, &v);
	regmap_update_bits(chg.map, FG_IMA_CFG, FG_IACS_CLR, 0);
}

/* Read one aligned 4-byte word of gauge SRAM */
static int fg_word(u16 addr, u8 *buf)
{
	u8 a[2] = { addr & 0xff, addr >> 8 };
	unsigned int v, b0, b1;
	int rc = -EIO, try;

	for (try = 0; try < 3; try++) {
		rc = regmap_read(chg.map, FG_CFG, &v);
		if (rc)
			return rc;
		if (v & FG_RIF_REQ) {
			usleep_range(4000, 4100);
			rc = -EBUSY;
			continue;
		}
		rc = regmap_update_bits(chg.map, FG_CFG, FG_RIF_REQ | FG_IACS_SLCT,
					FG_RIF_REQ | FG_IACS_SLCT);
		if (!rc)
			rc = regmap_write(chg.map, FG_CTL, 0);
		if (!rc)
			rc = fg_ready();
		if (!rc)
			rc = regmap_bulk_write(chg.map, FG_ADDR, a, 2);
		if (!rc)
			rc = fg_ready();
		if (!rc)
			rc = regmap_read(chg.map, FG_BEAT, &b0);
		if (!rc)
			rc = regmap_bulk_read(chg.map, FG_RD, buf, 4);
		if (!rc)
			rc = fg_ready();
		if (!rc)
			rc = regmap_read(chg.map, FG_BEAT, &b1);
		if (rc)
			fg_clear();
		else if ((b0 ^ b1) & 0xf)
			rc = -EAGAIN;
		regmap_update_bits(chg.map, FG_CFG, FG_RIF_REQ | FG_IACS_SLCT, 0);
		if (!rc)
			return 0;
	}
	return rc;
}

static int fg_u16(u16 addr, int offset, u16 *out)
{
	u8 b[8];
	int rc;

	addr += offset & ~3;
	offset &= 3;
	mutex_lock(&chg.fg_lock);
	rc = fg_word(addr, b);
	if (!rc && offset == 3)
		rc = fg_word(addr + 4, b + 4);
	mutex_unlock(&chg.fg_lock);
	*out = b[offset] | b[offset + 1] << 8;
	return rc;
}

/* 152.587 uV or uA per step */
static int fg_volt_uv(int *uv)
{
	u16 v;
	int rc = fg_u16(0x5cc, 1, &v);

	*uv = div_u64((u64)v * 152587, 1000);
	return rc;
}

static int fg_current_ua(int *ua)	/* positive: charging */
{
	u16 v;
	int rc = fg_u16(0x5cc, 3, &v);

	*ua = -(int)div_s64((s64)(s16)v * 152587, 1000);
	return rc;
}

static int fg_temp(int *decic)
{
	u16 v;
	int rc = fg_u16(0x550, 2, &v);

	*decic = v * 625 / 1000 - 2730;
	return rc ?: (*decic < -600 || *decic > 1500) ? -ENODATA : 0;
}

static int fg_capacity(int *pct)
{
	unsigned int a, b;
	int rc, try;

	for (try = 0; try < 5; try++) {
		rc = regmap_read(chg.map, FG_SOC, &a) ?: regmap_read(chg.map, FG_SOC + 1, &b);
		if (rc)
			return rc;
		if (a == b) {
			*pct = DIV_ROUND_CLOSEST(a * 100, 255);
			return 0;
		}
	}
	return -EIO;
}

static int bat_get(struct power_supply *psy, enum power_supply_property psp,
		   union power_supply_propval *val)
{
	unsigned int v;
	int rc;

	switch (psp) {
	case POWER_SUPPLY_PROP_STATUS:
		rc = fg_current_ua(&val->intval);
		if (rc)
			return rc;
		if (val->intval > 20000)
			val->intval = POWER_SUPPLY_STATUS_CHARGING;
		else if (val->intval < -20000)
			val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		else
			val->intval = POWER_SUPPLY_STATUS_NOT_CHARGING;
		return 0;
	case POWER_SUPPLY_PROP_PRESENT:
		rc = regmap_read(chg.map, 0x4110, &v);
		val->intval = !(v & BIT(6));
		return rc;
	case POWER_SUPPLY_PROP_CAPACITY:
		return fg_capacity(&val->intval);
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		return fg_volt_uv(&val->intval);
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		return fg_current_ua(&val->intval);
	case POWER_SUPPLY_PROP_TEMP:
		return fg_temp(&val->intval);
	default:
		return -EINVAL;
	}
}

static const enum power_supply_property bat_props[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_TEMP,
};

static const struct power_supply_desc bat_desc = {
	.name = "battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = bat_props,
	.num_properties = ARRAY_SIZE(bat_props),
	.get_property = bat_get,
};

static int sec_update(unsigned int reg, unsigned int mask, unsigned int val)
{
	int rc = regmap_write(chg.map, (reg & 0xff00) + SEC_ACCESS, 0xa5);

	return rc ?: regmap_update_bits(chg.map, reg, mask, val);
}

static int set_limit(unsigned int mv)
{
	int rc;

	if (mv < LIMIT_MIN_MV || mv > LIMIT_MAX_MV)
		return -EINVAL;
	rc = sec_update(FV_CFG, FV_MASK, 5 + (mv - 3600) / 20);
	if (!rc)
		limit_mv = mv - (mv - 3600) % 20;
	return rc;
}

static int set_drain(bool on)
{
	int rc = regmap_update_bits(chg.map, CMD_IL, USB_SUSPEND, on ? USB_SUSPEND : 0);

	if (!rc && on != chg.draining)
		pr_info("zs570kl-battery: USB input %s\n",
			on ? "paused, draining to the limit" : "on");
	if (!rc)
		chg.draining = on;
	return rc;
}

static int set_charging(bool on)
{
	int rc = regmap_update_bits(chg.map, CMD_CHG, CMD_CHG_OFF, on ? 0 : CMD_CHG_OFF);

	if (!rc && on != chg.charging)
		pr_info("zs570kl-battery: charging %s\n", on ? "on" : "off");
	if (!rc)
		chg.charging = on;
	return rc;
}

/* 2 A from wall chargers; 500 mA from a computer (what our gadget asks for, the chip starts at 100). */
static void update_input_limit(void)
{
	unsigned int type, sts, il, cmd, mode;
	bool wall;

	if (regmap_read(chg.map, IDEV_STS, &type) || regmap_read(chg.map, USB_RT_STS, &sts) ||
	    regmap_read(chg.map, IL_CFG, &il) || regmap_read(chg.map, CMD_IL, &cmd) ||
	    !(sts & USB_SRC_DET))
		return;
	wall = type & IDEV_WALL;
	mode = wall ? USB_HC_MODE : USB_500MA;
	if ((cmd & (USB_HC_MODE | USB_500MA)) == mode && (!wall || (il & IL_MASK) == IL_2000MA))
		return;
	/* Restart AICL so that it settles on the new limit */
	if (wall && (sec_update(AICL_CFG, AICL_EN, 0) || sec_update(IL_CFG, IL_MASK, IL_2000MA) ||
		     sec_update(AICL_CFG, AICL_EN, AICL_EN)))
		return;
	if (regmap_update_bits(chg.map, CMD_IL, USB_HC_MODE | USB_500MA, mode))
		return;
	pr_info("zs570kl-battery: %s, input limit %u mA\n", wall ? "wall charger" : "computer",
		wall ? 2000 : 500);
}

/* Called with the lock held. Without good readings: USB on, charge up to the float voltage. */
static void apply_policy(void)
{
	bool drain = false, charge = true;
	int uv, pct;

	if (!fg_volt_uv(&uv) && !fg_capacity(&pct) && uv > DRAIN_FLOOR_MV * 1000) {
		switch (chg.behaviour) {
		case POWER_SUPPLY_CHARGE_BEHAVIOUR_FORCE_DISCHARGE:
			drain = true;
			charge = false;
			break;
		case POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE:
			charge = false;
			break;
		default:
			drain = pct > limit_pct + (chg.draining ? 0 : DRAIN_START_PCT);
			charge = pct < start_pct || (chg.charging && pct < limit_pct);
		}
	} else if (chg.behaviour == POWER_SUPPLY_CHARGE_BEHAVIOUR_FORCE_DISCHARGE) {
		chg.behaviour = POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO;
	}
	set_charging(charge);
	set_drain(drain);
}

static void poll_work(struct work_struct *work)
{
	mutex_lock(&chg.lock);
	update_input_limit();
	apply_policy();
	mutex_unlock(&chg.lock);
	schedule_delayed_work(&chg.work, msecs_to_jiffies(POLL_MS));
}

static int chg_get(struct power_supply *psy, enum power_supply_property psp,
		   union power_supply_propval *val)
{
	unsigned int v = 0;
	int rc = 0;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		rc = regmap_read(chg.map, USB_RT_STS, &v);
		/* the input can latch off with a charger still detected; only a replug clears that */
		val->intval = (v & USB_SRC_DET) && !(v & USB_UV);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		rc = regmap_read(chg.map, FV_CFG, &v);
		val->intval = (3600 + 20 * ((int)(v & FV_MASK) - 5)) * 1000;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX:
		val->intval = LIMIT_MAX_MV * 1000;
		break;
	case POWER_SUPPLY_PROP_CHARGE_CONTROL_START_THRESHOLD:
		val->intval = start_pct;
		break;
	case POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD:
		val->intval = limit_pct;
		break;
	case POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR:
		val->intval = chg.behaviour;
		break;
	default:
		return -EINVAL;
	}
	return rc;
}

static int chg_set(struct power_supply *psy, enum power_supply_property psp,
		   const union power_supply_propval *val)
{
	int rc = -EINVAL;

	if (!control)
		return -EPERM;
	mutex_lock(&chg.lock);
	if (psp == POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE) {
		rc = set_limit(val->intval / 1000);
	} else if (psp == POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR) {
		chg.behaviour = val->intval;
		rc = 0;
	} else if (psp == POWER_SUPPLY_PROP_CHARGE_CONTROL_START_THRESHOLD) {
		if (val->intval >= 10 && val->intval < limit_pct) {
			start_pct = val->intval;
			rc = 0;
		}
	} else if (psp == POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD) {
		if (val->intval > start_pct && val->intval >= 20 && val->intval <= 100) {
			limit_pct = val->intval;
			rc = 0;
		}
	}
	if (!rc)
		apply_policy();
	mutex_unlock(&chg.lock);
	return rc;
}

static int chg_writeable(struct power_supply *psy, enum power_supply_property psp)
{
	return psp == POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE ||
	       psp == POWER_SUPPLY_PROP_CHARGE_CONTROL_START_THRESHOLD ||
	       psp == POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD ||
	       psp == POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR;
}

static const enum power_supply_property chg_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX,
	POWER_SUPPLY_PROP_CHARGE_CONTROL_START_THRESHOLD,
	POWER_SUPPLY_PROP_CHARGE_CONTROL_END_THRESHOLD,
	POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR,
};

static const struct power_supply_desc chg_desc = {
	.name = "charger",
	.type = POWER_SUPPLY_TYPE_USB,
	.charge_behaviours = BIT(POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO) |
			     BIT(POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE) |
			     BIT(POWER_SUPPLY_CHARGE_BEHAVIOUR_FORCE_DISCHARGE),
	.properties = chg_props,
	.num_properties = ARRAY_SIZE(chg_props),
	.get_property = chg_get,
	.set_property = chg_set,
	.property_is_writeable = chg_writeable,
};

/* Whether a connected charger may switch the phone on. The power button always can. */
static void charger_wakes(bool on)
{
	unsigned int main = 0, sub = 0;

	if (!chg.pm || regmap_read(chg.pm, PON_TRIGGER_EN, &main) || !(main & PON_KPDPWR))
		return;
	regmap_update_bits(chg.map, PON_TRIGGER_EN, PON_USB_DC_CHG, on ? PON_USB_DC_CHG : 0);
	regmap_update_bits(chg.pm, PON_TRIGGER_EN, PON_PON1, on ? PON_PON1 : 0);
	regmap_read(chg.pm, PON_TRIGGER_EN, &main);
	regmap_read(chg.map, PON_TRIGGER_EN, &sub);
	pr_info("zs570kl-battery: charger %s switch the phone on, triggers %#x %#x\n",
		on ? "may" : "will not", main, sub);
}

/* The PMIC keeps its registers over a warm reset: never reboot with USB paused. */
static int chg_reboot(struct notifier_block *nb, unsigned long action, void *data)
{
	cancel_delayed_work_sync(&chg.work);
	set_drain(false);
	set_charging(true);
	if (action == SYS_POWER_OFF && stay_off)
		charger_wakes(false);
	return NOTIFY_DONE;
}

static struct notifier_block chg_reboot_nb = { .notifier_call = chg_reboot };

static int start_control(void)
{
	int rc;

	if (limit_pct < 20 || limit_pct > 100 || start_pct < 10 || start_pct >= limit_pct)
		return -EINVAL;
	rc = set_limit(limit_mv);
	if (!rc)
		rc = regmap_update_bits(chg.map, CMD_CHG, CMD_CHG_OFF, CMD_CHG_OFF);
	if (!rc)
		rc = sec_update(CHGR_CFG2, CFG2_EN_SRC | CFG2_EN_POL | CFG2_NO_RECHG, CFG2_EN_POL);
	return rc ?: set_drain(false);
}

static struct spmi_device *pmic_get(u32 want)
{
	struct device_node *arb, *np;
	struct spmi_device *sdev = NULL;
	u32 sid;

	arb = of_find_compatible_node(NULL, NULL, "qcom,spmi-pmic-arb");
	for_each_available_child_of_node(arb, np) {
		if (of_property_read_u32_index(np, "reg", 0, &sid) || sid != want)
			continue;
		sdev = spmi_find_device_by_of_node(np);
		of_node_put(np);
		break;
	}
	of_node_put(arb);
	return sdev;
}

static int __init chg_init(void)
{
	unsigned int type, sub, usb, pmic, fg;
	int rc;

	if (!of_machine_is_compatible("asus,zs570kl"))
		return -ENODEV;
	chg.sdev = pmic_get(2);
	if (!chg.sdev)
		return -ENODEV;
	chg.map = dev_get_regmap(&chg.sdev->dev, NULL);
	rc = -ENODEV;
	if (!chg.map)
		goto put;
	/* Only touch the registers if this really is a PMI8996 with the full SMBCHG */
	if (regmap_read(chg.map, 0x105, &pmic) || regmap_read(chg.map, 0x1004, &type) ||
	    regmap_read(chg.map, 0x1005, &sub) || regmap_read(chg.map, 0x1305, &usb) ||
	    regmap_read(chg.map, FG_REV_MAJOR, &fg) ||
	    pmic != 0x13 || type != 2 || sub != 1 || usb != 4 || fg != 3)
		goto put;

	mutex_init(&chg.lock);
	mutex_init(&chg.fg_lock);
	INIT_DELAYED_WORK(&chg.work, poll_work);
	chg.behaviour = POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO;
	if (control) {
		rc = start_control();
		if (rc)
			goto put;
	}
	chg.bat = power_supply_register(&chg.sdev->dev, &bat_desc, NULL);
	if (IS_ERR(chg.bat)) {
		rc = PTR_ERR(chg.bat);
		goto put;
	}
	chg.psy = power_supply_register(&chg.sdev->dev, &chg_desc, NULL);
	if (IS_ERR(chg.psy)) {
		rc = PTR_ERR(chg.psy);
		power_supply_unregister(chg.bat);
		goto put;
	}
	if (control) {
		chg.pmdev = pmic_get(0);
		if (chg.pmdev)
			chg.pm = dev_get_regmap(&chg.pmdev->dev, NULL);
		charger_wakes(true);
		register_reboot_notifier(&chg_reboot_nb);
		schedule_delayed_work(&chg.work, 0);
		pr_info("zs570kl-battery: holding %d-%d%%, at most %u mV\n", start_pct, limit_pct, limit_mv);
	}
	return 0;
put:
	put_device(&chg.sdev->dev);
	return rc;
}
module_init(chg_init);

static void __exit chg_exit(void)
{
	if (control) {
		unregister_reboot_notifier(&chg_reboot_nb);
		cancel_delayed_work_sync(&chg.work);
	}
	power_supply_unregister(chg.psy);
	power_supply_unregister(chg.bat);
	if (control) {
		set_drain(false);
		set_charging(true);
	}
	if (chg.pmdev)
		put_device(&chg.pmdev->dev);
	put_device(&chg.sdev->dev);
}
module_exit(chg_exit);

MODULE_DESCRIPTION("ZenFone 3 Deluxe battery gauge and charge limiter");
MODULE_LICENSE("GPL");
