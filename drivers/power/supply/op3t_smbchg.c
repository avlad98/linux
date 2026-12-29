// SPDX-License-Identifier: GPL-2.0
/*
 * Minimal PMI8996 (SMBCHG) charge limiter for the OnePlus 3T.
 *
 * The bootloader sets the charger up; this only lowers the float voltage, lets
 * the charger top up by itself, and suspends USB input while the battery is
 * above the limit. Register meanings are from OnePlus' qpnp-smbcharger.c.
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
#define CMD_OTG_ON	BIT(0)	/* 5 V out of the USB port, made from the battery */
#define OTG_TRIM6	0x11f6
#define OTG_NO_SKIP	BIT(2)	/* no pulse skipping while the 5 V output is on */
#define USB_RT_STS	0x1310
#define OTG_FAIL	BIT(3)	/* battery too low for the 5 V output */
#define OTG_OC		BIT(4)	/* too much current drawn */
#define USB_SRC_DET	BIT(2)
#define CMD_IL		0x1340
#define USB_SUSPEND	BIT(4)
#define IL_CFG		0x13f2
#define IL_MASK		0x1f
#define IL_1500MA	13
#define IL_2000MA	20
#define AICL_CFG	0x13f3
#define AICL_EN		BIT(2)	/* back off when the charger's voltage sags */
#define IDEV_STS	0x1608
#define IDEV_WALL	(BIT(5) | BIT(6))	/* "other" or dedicated charger, not a computer */
#define PON_TRIGGER_EN	0x0880	/* what may switch the phone on */
#define PON_KPDPWR	BIT(7)	/* power button; never disable this one */
#define PON_USB_DC_CHG	(BIT(4) | BIT(3))	/* PMI8996: a connected charger */
#define PON_PON1	BIT(5)	/* PM8994: PMI8996 passing the charger on. On the PMI8996 it is
				 * how the PM8994 starts it, so leave it alone there. */
#define SEC_ACCESS	0xd0	/* write 0xa5 here before each protected register */

#define LIMIT_MIN_MV	3700
#define LIMIT_MAX_MV	4300
#define DRAIN_START_MV	80	/* drain when this far above the limit */
#define DRAIN_FLOOR_MV	3650	/* never keep USB off below this */
#define BAT_MOHM	120	/* measured: 1.45 A of load dips the battery by ~180 mV */
#define POLL_MS		10000
#define OTG_START_MV	3600	/* battery needed to turn the 5 V output on, */
#define OTG_STOP_MV	3500	/* and to keep it on */

static unsigned int limit_mv = 3920;
module_param(limit_mv, uint, 0444);
MODULE_PARM_DESC(limit_mv, "Battery charge limit in mV at load, 3700-4300");

static bool stay_off = true;
module_param(stay_off, bool, 0644);
MODULE_PARM_DESC(stay_off, "After power off, a connected charger does not switch the phone on again");

int op3t_smbchg_otg(bool on);	/* also declared in op3t_typec.c */
int op3t_smbchg_otg_status(void);

static const u16 ilim_ma[32] = {
	300, 400, 500, 600, 700, 800, 900, 1000, 1100, 1200, 1300, 1400, 1450, 1500, 1550, 1600,
	1700, 1800, 1900, 1950, 2000, 2050, 2100, 2200, 2300, 2400, 2500, 2600, 2700, 2800, 2900, 3000,
};

static struct {
	struct regmap *map;
	struct spmi_device *sdev;
	struct regmap *pm;		/* PM8994, for the power-on triggers only */
	struct spmi_device *pmdev;
	struct power_supply *psy;
	struct delayed_work work;
	struct mutex lock;
	int behaviour;
	bool draining;
	bool otg;
} chg;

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
		pr_info("op3t-smbchg: USB input %s\n", on ? "paused, draining to the limit" : "on");
	if (!rc)
		chg.draining = on;
	return rc;
}

/* 2 A from wall chargers, the bootloader's 1.5 A from anything else. */
static void update_input_limit(void)
{
	unsigned int type, sts, il, want;

	if (regmap_read(chg.map, IDEV_STS, &type) || regmap_read(chg.map, USB_RT_STS, &sts) ||
	    regmap_read(chg.map, IL_CFG, &il))
		return;
	want = (sts & USB_SRC_DET) && (type & IDEV_WALL) ? IL_2000MA : IL_1500MA;
	if ((il & IL_MASK) == want)
		return;
	/* Restart AICL so that it settles on the new limit */
	if (sec_update(AICL_CFG, AICL_EN, 0) || sec_update(IL_CFG, IL_MASK, want) ||
	    sec_update(AICL_CFG, AICL_EN, AICL_EN))
		return;
	pr_info("op3t-smbchg: input limit %u mA\n", ilim_ma[want]);
}

/* Battery voltage; *rest_mv is corrected for the dip (or rise) caused by the current. */
static int battery_mv(int *rest_mv)
{
	struct power_supply *bat = power_supply_get_by_name("bq27541-0");
	union power_supply_propval v;
	int rc;

	if (!bat)
		return -ENODEV;
	rc = power_supply_get_property(bat, POWER_SUPPLY_PROP_VOLTAGE_NOW, &v);
	if (!rc) {
		int mv = v.intval / 1000;

		*rest_mv = mv;
		if (!power_supply_get_property(bat, POWER_SUPPLY_PROP_CURRENT_NOW, &v))
			*rest_mv = mv - v.intval / 1000 * BAT_MOHM / 1000; /* negative: discharging */
		v.intval = mv * 1000;
	}
	power_supply_put(bat);
	return rc ?: v.intval / 1000;
}

/* Called with the lock held. Anything unexpected turns USB power back on. */
static void apply_policy(void)
{
	int rest = 0, mv = battery_mv(&rest);
	bool drain = false;

	if (mv > DRAIN_FLOOR_MV) {
		if (chg.behaviour == POWER_SUPPLY_CHARGE_BEHAVIOUR_FORCE_DISCHARGE)
			drain = true;
		else if (chg.behaviour == POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO)
			drain = rest > (int)limit_mv + (chg.draining ? 0 : DRAIN_START_MV);
	} else if (chg.behaviour == POWER_SUPPLY_CHARGE_BEHAVIOUR_FORCE_DISCHARGE) {
		chg.behaviour = POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO;
		regmap_update_bits(chg.map, CMD_CHG, CMD_CHG_OFF, 0);
	}
	set_drain(drain);
}

/* Called with the lock held. */
static int set_otg(bool on)
{
	int rc = 0;

	if (on) {
		rc = sec_update(OTG_TRIM6, OTG_NO_SKIP, OTG_NO_SKIP);
		msleep(20);
	}
	if (!rc)
		rc = regmap_update_bits(chg.map, CMD_CHG, CMD_OTG_ON, on ? CMD_OTG_ON : 0);
	if (!on || rc)
		sec_update(OTG_TRIM6, OTG_NO_SKIP, 0);
	if (!rc && on != chg.otg)
		pr_info("op3t-smbchg: 5 V output %s\n", on ? "on" : "off");
	if (!rc)
		chg.otg = on;
	return rc;
}

/*
 * Power a USB device from the battery. Refused while something else powers the
 * port or when the battery is low. Used by op3t_typec.
 */
int op3t_smbchg_otg(bool on)
{
	unsigned int sts;
	int rc, rest;

	if (!chg.psy)
		return -ENODEV;
	mutex_lock(&chg.lock);
	if (on && !chg.otg) {
		rc = set_drain(false);
		if (!rc)
			rc = regmap_read(chg.map, USB_RT_STS, &sts);
		if (!rc && (sts & USB_SRC_DET))
			rc = -EBUSY;
		if (!rc && battery_mv(&rest) < OTG_START_MV)
			rc = -ENODATA;
		if (!rc)
			rc = set_otg(true);
	} else {
		rc = on ? 0 : set_otg(false);
	}
	mutex_unlock(&chg.lock);
	power_supply_changed(chg.psy);
	return rc;
}
EXPORT_SYMBOL_GPL(op3t_smbchg_otg);

/* 1: on and fine, 0: off, negative: on but failing (overcurrent or low battery) */
int op3t_smbchg_otg_status(void)
{
	unsigned int sts, cmd;
	int rc, rest;

	if (!chg.psy)
		return -ENODEV;
	mutex_lock(&chg.lock);
	rc = regmap_read(chg.map, USB_RT_STS, &sts) ?: regmap_read(chg.map, CMD_CHG, &cmd);
	if (!rc)
		rc = chg.otg && (cmd & CMD_OTG_ON);
	if (rc == 1 && (sts & OTG_OC))
		rc = -EOVERFLOW;
	else if (rc == 1 && ((sts & OTG_FAIL) || battery_mv(&rest) < OTG_STOP_MV))
		rc = -ENODATA;
	mutex_unlock(&chg.lock);
	return rc;
}
EXPORT_SYMBOL_GPL(op3t_smbchg_otg_status);

static void poll_work(struct work_struct *work)
{
	mutex_lock(&chg.lock);
	if (!chg.otg) {		/* the charger is idle while it makes 5 V */
		update_input_limit();
		apply_policy();
	}
	mutex_unlock(&chg.lock);
	schedule_delayed_work(&chg.work, msecs_to_jiffies(POLL_MS));
}

static int chg_get(struct power_supply *psy, enum power_supply_property psp,
		   union power_supply_propval *val)
{
	unsigned int v;
	int rc = 0;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		rc = regmap_read(chg.map, USB_RT_STS, &v);
		val->intval = !chg.otg && (v & USB_SRC_DET);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		rc = regmap_read(chg.map, FV_CFG, &v);
		val->intval = (3600 + 20 * ((int)(v & FV_MASK) - 5)) * 1000;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX:
		val->intval = LIMIT_MAX_MV * 1000;
		break;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		rc = regmap_read(chg.map, IL_CFG, &v);
		val->intval = ilim_ma[v & IL_MASK] * 1000;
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

	mutex_lock(&chg.lock);
	if (psp == POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE) {
		rc = set_limit(val->intval / 1000);
	} else if (psp == POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR) {
		rc = regmap_update_bits(chg.map, CMD_CHG, CMD_CHG_OFF,
			val->intval == POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE ? CMD_CHG_OFF : 0);
		if (!rc)
			chg.behaviour = val->intval;
	}
	if (!rc && !chg.otg)
		apply_policy();
	mutex_unlock(&chg.lock);
	return rc;
}

static int chg_writeable(struct power_supply *psy, enum power_supply_property psp)
{
	return psp == POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE ||
	       psp == POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR;
}

static const enum power_supply_property chg_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE_MAX,
	POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
	POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR,
};

static const struct power_supply_desc chg_desc = {
	.name = "pmi8996-charger",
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
	pr_info("op3t-smbchg: charger %s switch the phone on, triggers %#x %#x\n",
		on ? "may" : "will not", main, sub);
}

/* The PMIC keeps its registers over a warm reset: never reboot with USB paused. */
static int chg_reboot(struct notifier_block *nb, unsigned long action, void *data)
{
	cancel_delayed_work_sync(&chg.work);
	mutex_lock(&chg.lock);
	set_otg(false);
	set_drain(false);
	mutex_unlock(&chg.lock);
	if (action == SYS_POWER_OFF && stay_off)
		charger_wakes(false);
	return NOTIFY_DONE;
}

static struct notifier_block chg_reboot_nb = { .notifier_call = chg_reboot };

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
	unsigned int type, sub, usb;
	int rc;

	if (!of_machine_is_compatible("oneplus,oneplus3t"))
		return -ENODEV;
	chg.sdev = pmic_get(2);
	chg.pmdev = pmic_get(0);
	if (chg.pmdev)
		chg.pm = dev_get_regmap(&chg.pmdev->dev, NULL);
	if (!chg.sdev) {
		rc = -ENODEV;
		goto put_pm;
	}
	chg.map = dev_get_regmap(&chg.sdev->dev, NULL);
	rc = -ENODEV;
	if (!chg.map)
		goto put;
	/* Only touch the registers if this really is the full SMBCHG */
	if (regmap_read(chg.map, 0x1004, &type) || regmap_read(chg.map, 0x1005, &sub) ||
	    regmap_read(chg.map, 0x1305, &usb) || type != 2 || sub != 1 || usb != 4)
		goto put;

	mutex_init(&chg.lock);
	INIT_DELAYED_WORK(&chg.work, poll_work);
	chg.behaviour = POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO;
	rc = set_limit(limit_mv);
	if (!rc)
		rc = regmap_update_bits(chg.map, CMD_CHG, CMD_CHG_OFF, 0);
	if (!rc)
		rc = sec_update(CHGR_CFG2, CFG2_EN_SRC | CFG2_EN_POL | CFG2_NO_RECHG, CFG2_EN_POL);
	if (!rc)
		rc = set_otg(false);
	if (!rc)
		rc = set_drain(false);
	if (rc)
		goto put;
	chg.psy = power_supply_register(&chg.sdev->dev, &chg_desc, NULL);
	if (IS_ERR(chg.psy)) {
		rc = PTR_ERR(chg.psy);
		goto put;
	}
	charger_wakes(true);
	register_reboot_notifier(&chg_reboot_nb);
	schedule_delayed_work(&chg.work, msecs_to_jiffies(POLL_MS));
	pr_info("op3t-smbchg: charge limit %u mV\n", limit_mv);
	return 0;
put:
	put_device(&chg.sdev->dev);
put_pm:
	if (chg.pmdev)
		put_device(&chg.pmdev->dev);
	return rc;
}
late_initcall(chg_init);

static void __exit chg_exit(void)
{
	unregister_reboot_notifier(&chg_reboot_nb);
	cancel_delayed_work_sync(&chg.work);
	power_supply_unregister(chg.psy);
	set_otg(false);
	set_drain(false);
	if (chg.pmdev)
		put_device(&chg.pmdev->dev);
	put_device(&chg.sdev->dev);
}
module_exit(chg_exit);

MODULE_DESCRIPTION("OnePlus 3T PMI8996 charge limiter");
MODULE_LICENSE("GPL");
