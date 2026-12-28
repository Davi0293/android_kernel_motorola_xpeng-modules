// SPDX-License-Identifier: GPL-2.0-only
/*
 * RedMagic OS 12 compatibility module: zte_misc
 *
 * Exposes /sys/module/zte_misc/parameters/ entries expected by ZteBatteryService,
 * zte-services.jar, and RedMagic charging policy daemons on Moto g200 (xpeng).
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>

extern int mmi_charger_set_bypass_charging(bool enable);
extern int mmi_charger_set_charge_limit(int percent);
extern int mmi_charger_get_charge_rate(void);

static int policy_enable = 1;
static int super_charge_mode;
static int screen_on = 1;
static int cc_connect;
static int charge_type_oem;
static int demo_charging_policy;
static int expired_charging_policy;
static int enable_to_shutdown;
static int charge_limit;
static int wireless_charging_signal_good;
static int wls_nu_cep;
static int wls_nu_iout;
static int wls_nu_usbtype;
static int wls_nu_vout;
static int wls_nu_vrect;

static int zte_policy_enable_set(const char *val, const struct kernel_param *kp)
{
	int ret = param_set_int(val, kp);

	if (!ret) {
		/* policy_enable=0 requests bypass/halt charging on ZTE stack */
		if (policy_enable == 0)
			mmi_charger_set_bypass_charging(true);
		else if (policy_enable == 1 && !demo_charging_policy)
			mmi_charger_set_bypass_charging(false);
	}
	return ret;
}

static const struct kernel_param_ops zte_policy_ops = {
	.set = zte_policy_enable_set,
	.get = param_get_int,
};

/*
 * Percent, 0 = off. Not a ZTE name: written by vendor.zte.ldd.cmd-service for "Battery protection > 80% upper limit",
 * which RedMagic's own charger driver gets as a command.
 */
static int zte_charge_limit_set(const char *val, const struct kernel_param *kp)
{
	int percent, ret = kstrtoint(val, 0, &percent);

	if (ret)
		return ret;
	ret = mmi_charger_set_charge_limit(percent);
	if (!ret)
		charge_limit = percent;
	return ret;
}

static const struct kernel_param_ops zte_charge_limit_ops = {
	.set = zte_charge_limit_set,
	.get = param_get_int,
};

static int zte_charge_type_oem_get(char *buffer, const struct kernel_param *kp)
{
	int rate = mmi_charger_get_charge_rate();
	int type = (rate >= 4) ? 7 : (rate == 3 ? 1 : 0);

	return sysfs_emit(buffer, "%d\n", type);
}

static const struct kernel_param_ops zte_charge_type_oem_ops = {
	.set = param_set_int,
	.get = zte_charge_type_oem_get,
};

module_param_cb(charge_limit, &zte_charge_limit_ops, &charge_limit, 0664);
module_param_cb(policy_enable, &zte_policy_ops, &policy_enable, 0664);
module_param(super_charge_mode, int, 0664);
module_param(screen_on, int, 0664);
module_param(cc_connect, int, 0664);
module_param_cb(charge_type_oem, &zte_charge_type_oem_ops, &charge_type_oem, 0664);
module_param(demo_charging_policy, int, 0664);
module_param(expired_charging_policy, int, 0664);
module_param(enable_to_shutdown, int, 0664);
module_param(wireless_charging_signal_good, int, 0664);
module_param(wls_nu_cep, int, 0664);
module_param(wls_nu_iout, int, 0664);
module_param(wls_nu_usbtype, int, 0664);
module_param(wls_nu_vout, int, 0664);
module_param(wls_nu_vrect, int, 0664);

static int __init zte_misc_init(void)
{
	pr_info("zte_misc: RedMagic OS 12 compatibility parameters ready\n");
	return 0;
}

static void __exit zte_misc_exit(void)
{
}

module_init(zte_misc_init);
module_exit(zte_misc_exit);

MODULE_DESCRIPTION("RedMagic OS 12 zte_misc parameter bridge for xpeng");
MODULE_LICENSE("GPL");
