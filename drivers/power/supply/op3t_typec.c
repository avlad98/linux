// SPDX-License-Identifier: GPL-2.0
/*
 * USB-C detection for the OnePlus 3T (FUSB301).
 *
 * Charger or computer connected: the phone takes power and is a USB device.
 * Adapter, hub or USB device connected: the phone gives 5 V and is the USB host.
 * Two devices that can be either (a laptop's USB-C port) are decided in favour
 * of taking power, as in OnePlus' type-c-fusb301.c, which the register meanings
 * and timings are from. Charging itself does not depend on this driver.
 *
 * A hub with its own charger looks like a charger, and the port cannot negotiate
 * (no USB PD). So when power arrives but no computer uses the USB network, act as
 * a host for a moment, without giving 5 V, and stay host if a USB device answers.
 */
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/of.h>
#include <linux/usb.h>
#include <linux/usb/role.h>
#include <linux/workqueue.h>

#define REG_ID		0x01
#define ID_FUSB301	0x12
#define REG_MODE	0x02
#define MODE_SRC	0x01
#define MODE_SNK	0x04
#define MODE_DRP	0x10
#define REG_MANUAL	0x04
#define MANUAL_UNATT_SRC	0x04
#define MANUAL_UNATT_SNK	0x08
#define REG_STAT	0x11
#define STAT_ATTACH	0x01
#define REG_TYPE	0x12
#define TYPE_SNK	0x08	/* the phone is the sink */
#define TYPE_SRC	0x10	/* the phone is the source */

#define POLL_MS		500
#define FAST_MS		50
#define TRY_SNK_MS	600
#define WAIT_SRC_MS	1000
#define PC_WAIT_MS	6000	/* time for a computer to set up the USB network */
#define DOCK_TRY_MS	3000	/* time for a hub to answer */
#define DOCK_TRIES	2
#define OTG_RETRIES	5	/* the inrush of some adapters trips the current limit */

int op3t_smbchg_otg(bool on);
int op3t_smbchg_otg_status(void);

enum state { IDLE, SINK, TRY_SNK, WAIT_SRC, HOST, FAILED, TRY_DOCK, DOCK };
static const char * const names[] = { "nothing", "charger or computer", "checking", "checking", "device", "device, no power",
	"charger or computer", "powered hub" };

static struct {
	struct i2c_client *i2c;
	struct usb_role_switch *sw;
	struct delayed_work work;
	enum state state;
	unsigned long deadline;
	int gone, retries, lasterr, dock_tries;
} tc;

static int state_get(char *buf, const struct kernel_param *kp)
{
	return sysfs_emit(buf, "%s\n", names[tc.state]);
}
static const struct kernel_param_ops state_ops = { .get = state_get };
module_param_cb(connected, &state_ops, NULL, 0444);
MODULE_PARM_DESC(connected, "What is plugged in");

static int is_device(struct usb_device *udev, void *data)
{
	return !!udev->parent;	/* anything but the phone's own root hubs */
}

static bool pc_connected(void)
{
	struct net_device *dev = dev_get_by_name(&init_net, "usb0");
	bool up = dev && netif_running(dev) && netif_carrier_ok(dev);

	dev_put(dev);
	return up;
}

static void enter(enum state s, unsigned int ms)
{
	if (s != tc.state && s != TRY_SNK && s != WAIT_SRC && s != TRY_DOCK &&
	    !(s == SINK && tc.state == TRY_DOCK))
		pr_info("op3t-typec: connected: %s\n", names[s]);
	tc.state = s;
	tc.deadline = jiffies + msecs_to_jiffies(ms);
	tc.gone = 0;
}

static void set_mode(u8 mode, u8 manual)
{
	i2c_smbus_write_byte_data(tc.i2c, REG_MODE, mode);
	if (manual)
		i2c_smbus_write_byte_data(tc.i2c, REG_MANUAL, manual);
}

static void host_off(void)
{
	op3t_smbchg_otg(false);
	usb_role_switch_set_role(tc.sw, USB_ROLE_DEVICE);
}

static void host_on(void)
{
	int rc = usb_role_switch_set_role(tc.sw, USB_ROLE_HOST);

	if (!rc)
		rc = op3t_smbchg_otg(true);
	if (rc) {
		pr_warn("op3t-typec: cannot power the device: %d\n", rc);
		host_off();
	}
	tc.retries = 0;
	enter(rc ? FAILED : HOST, 0);
}

static void check_power(void)
{
	int rc = op3t_smbchg_otg_status();

	if (rc == 1)
		return;
	op3t_smbchg_otg(false);
	if (rc == -EOVERFLOW && tc.retries++ < OTG_RETRIES) {
		msleep(20);
		if (!op3t_smbchg_otg(true))
			return;
	}
	pr_warn("op3t-typec: 5 V output failed (%d), off until the device is unplugged\n", rc);
	host_off();
	enter(FAILED, 0);
}

static void poll(struct work_struct *work)
{
	int stat = i2c_smbus_read_byte_data(tc.i2c, REG_STAT);
	int type = i2c_smbus_read_byte_data(tc.i2c, REG_TYPE);
	bool late = time_after(jiffies, tc.deadline), on, snk, src;

	if (stat < 0 || type < 0) {
		if (!tc.lasterr)
			pr_warn("op3t-typec: chip does not answer\n");
		tc.lasterr = 1;
		if (tc.state == HOST && ++tc.gone > 5) {
			host_off();
			enter(FAILED, 0);
		}
		goto out;
	}
	tc.lasterr = 0;
	on = stat & STAT_ATTACH;
	snk = on && (type & TYPE_SNK);
	src = on && (type & TYPE_SRC);

	switch (tc.state) {
	case IDLE:
		tc.dock_tries = 0;
		if (snk) {
			enter(SINK, PC_WAIT_MS);
		} else if (src) {
			set_mode(MODE_SNK, MANUAL_UNATT_SNK);
			enter(TRY_SNK, TRY_SNK_MS);
		}
		break;
	case TRY_SNK:
		if (snk) {
			enter(SINK, PC_WAIT_MS);
		} else if (late) {
			set_mode(MODE_SRC, MANUAL_UNATT_SRC);
			enter(WAIT_SRC, WAIT_SRC_MS);
		}
		break;
	case WAIT_SRC:
		if (src) {
			host_on();
		} else if (late) {
			set_mode(MODE_DRP, 0);
			enter(IDLE, 0);
		}
		break;
	case HOST:
		if (src) {
			tc.gone = 0;
			check_power();
			break;
		}
		fallthrough;
	case SINK:
	case FAILED:
	case TRY_DOCK:
	case DOCK:
		if (on)
			tc.gone = 0;
		else if (++tc.gone >= 2) {
			if (tc.state == HOST || tc.state == TRY_DOCK || tc.state == DOCK)
				host_off();
			set_mode(MODE_DRP, 0);
			enter(IDLE, 0);
			break;
		}
		if (!on || !late)
			break;
		if (tc.state == SINK && tc.dock_tries < DOCK_TRIES) {
			if (pc_connected()) {
				tc.dock_tries = DOCK_TRIES;
				break;
			}
			tc.dock_tries++;
			if (!usb_role_switch_set_role(tc.sw, USB_ROLE_HOST))
				enter(TRY_DOCK, DOCK_TRY_MS);
		} else if (tc.state == TRY_DOCK) {
			if (usb_for_each_dev(NULL, is_device)) {
				enter(DOCK, 0);
			} else {
				host_off();
				enter(SINK, 2 * PC_WAIT_MS);
			}
		}
		break;
	}
out:
	schedule_delayed_work(&tc.work, msecs_to_jiffies(
		tc.state == TRY_SNK || tc.state == WAIT_SRC ? FAST_MS : POLL_MS));
}

static struct usb_role_switch *find_switch(void)
{
	struct device_node *np;
	struct usb_role_switch *sw = NULL;

	for_each_compatible_node(np, NULL, "snps,dwc3") {
		if (of_property_read_bool(np, "usb-role-switch")) {
			sw = usb_role_switch_find_by_fwnode(of_fwnode_handle(np));
			of_node_put(np);
			break;
		}
	}
	return sw;
}

static int __init tc_init(void)
{
	struct device_node *np;
	struct i2c_adapter *adap;
	int id, stat, type;

	if (!of_machine_is_compatible("oneplus,oneplus3t"))
		return -ENODEV;
	np = of_find_node_by_path("/soc@0/i2c@75b5000");
	adap = of_get_i2c_adapter_by_node(np);
	of_node_put(np);
	if (!adap)
		return -ENODEV;
	tc.i2c = i2c_new_dummy_device(adap, 0x21);
	i2c_put_adapter(adap);
	if (IS_ERR(tc.i2c))
		return PTR_ERR(tc.i2c);
	id = i2c_smbus_read_byte_data(tc.i2c, REG_ID);
	stat = i2c_smbus_read_byte_data(tc.i2c, REG_STAT);
	type = i2c_smbus_read_byte_data(tc.i2c, REG_TYPE);
	tc.sw = find_switch();
	if (id != ID_FUSB301 || stat < 0 || type < 0 || IS_ERR_OR_NULL(tc.sw)) {
		pr_err("op3t-typec: chip id %d, role switch %d\n", id, PTR_ERR_OR_ZERO(tc.sw));
		if (!IS_ERR_OR_NULL(tc.sw))
			usb_role_switch_put(tc.sw);
		i2c_unregister_device(tc.i2c);
		return -ENODEV;
	}
	INIT_DELAYED_WORK(&tc.work, poll);
	/* Changing the mode disconnects for a moment: leave a charger alone */
	if (!(stat & STAT_ATTACH) || !(type & TYPE_SNK))
		set_mode(MODE_DRP, 0);
	pr_info("op3t-typec: watching the USB port\n");
	tc.deadline = jiffies + msecs_to_jiffies(2 * PC_WAIT_MS);	/* the USB network may still be starting */
	schedule_delayed_work(&tc.work, 0);
	return 0;
}
module_init(tc_init);

static void __exit tc_exit(void)
{
	cancel_delayed_work_sync(&tc.work);
	if (tc.state == HOST || tc.state == TRY_DOCK || tc.state == DOCK)
		host_off();
	if (tc.state != SINK && tc.state != TRY_DOCK && tc.state != DOCK)
		set_mode(MODE_SNK, 0);
	usb_role_switch_put(tc.sw);
	i2c_unregister_device(tc.i2c);
}
module_exit(tc_exit);

MODULE_DESCRIPTION("OnePlus 3T USB-C detection");
MODULE_LICENSE("GPL");
