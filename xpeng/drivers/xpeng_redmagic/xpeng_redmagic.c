// SPDX-License-Identifier: GPL-2.0-only
/*
 * RedMagic OS 12 hardware & compatibility bridge for Moto g200 (xpeng, SM8350).
 *
 * Bridges real xpeng hardware where present and exposes stateful virtual nodes
 * for RedMagic-only peripherals absent on xpeng:
 *  - Charge Separation: wires /sys/class/qcom-battery/battery_charging_enabled
 *    to mmi_charger bypass charging.
 *  - Touch Gaming: /proc/touchscreen/ -> nova_0flash_mmi polling/jitter/edge.
 *  - Double tap on the dark screen -> "zte_touch" uevent, shows RedMagic's clock.
 *  - IFAS CPU freq limits: /sys/kernel/ifas/cpu_{min,max}_freq_limit_cluster*
 *    -> real SM8350 cpufreq freq_qos (clusters 0=cpu0, 1=cpu4, 2=cpu7).
 *  - Game modes: /sys/kernel/ifas/{skin,xo,cpu4,cpu7}_temp and thermal_profile.
 *  - Nubia scheduler & thermal boost: /sys/nbia/, /sys/zte/throttle_boost.
 *  - Display procfs nodes: /proc/driver/lcd_*.
 *  - Virtual peripherals: /sys/kernel/fan/, /sys/class/leds/{aw22xxx_led,
 *    cs_press_{0,1},sar{0,1},skey{0,1}}, /sys/class/zte_power_supply/zte_battery,
 *    /sys/nubia_hw_version/.
 */

#include <linux/cpufreq.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/pm_qos.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/thermal.h>
#include <linux/uaccess.h>

/* Exported by in-tree qti_battery_charger.ko */
extern int qti_bc_register_bypass_ops(int (*set_bypass)(bool enable),
				      int (*get_bypass)(void));
extern void qti_bc_unregister_bypass_ops(void);
extern int qti_bc_register_oem_chg_type_op(int (*get_oem_chg_type)(void));
extern void qti_bc_unregister_oem_chg_type_op(void);

/* Exported by mmi_charger.ko */
extern int mmi_charger_set_bypass_charging(bool enable);
extern int mmi_charger_get_bypass_charging(void);
extern int mmi_charger_get_charge_rate(void);

/*
 * Map mmi_charger charge_rate (0=NONE, 1=NORMAL, 2=WEAK, 3=TURBO 12.5-25W,
 * 4=TURBO_30W 25-40W, 5=HYPER >=40W) to ZteBatteryService oem_chg_type
 * (0=Charging, 1=Fast charging, 7=Super Charging).
 */
static int rm_get_oem_charger_type(void)
{
	int rate = mmi_charger_get_charge_rate();

	if (rate >= 4)
		return 7;
	if (rate == 3)
		return 1;
	return 0;
}

/* Exported by nova_0flash_mmi.ko */
extern int nvt_mmi_set_polling_rate_hz(uint32_t hz);
extern uint32_t nvt_mmi_get_polling_rate_hz(void);
extern int nvt_mmi_set_jitter_enable(bool enable);
extern int nvt_mmi_set_first_filter_enable(bool enable);
extern int nvt_mmi_set_edge_rotate(int mode, int rotate);

/* Exported by touchscreen_mmi.ko */
extern void ts_mmi_set_double_tap_hook(bool (*hook)(void));
extern void ts_mmi_set_double_tap_wakes(bool wakes);

/* =========================================================================
 * 1. /proc/touchscreen/ -> nova_0flash_mmi gaming bridge
 * ========================================================================= */

struct rm_proc_node {
	const char *name;
	char val[64];
	int (*on_write)(struct rm_proc_node *node, const char *buf);
};

static DEFINE_MUTEX(rm_proc_lock);
static struct proc_dir_entry *tp_proc_dir;
static int rm_tp_edge_mode;
static int rm_tp_rot_mode;

static int rm_tp_play_game_write(struct rm_proc_node *node, const char *buf)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return 0;

	/* Gaming ON -> 576 Hz polling; OFF -> default adaptive (0) */
	nvt_mmi_set_polling_rate_hz(v ? 576 : 0);
	return 0;
}

static int rm_tp_report_rate_write(struct rm_proc_node *node, const char *buf)
{
	int v = 0;
	uint32_t hz;

	if (kstrtoint(buf, 0, &v) < 0)
		return 0;

	/*
	 * RedMagic writes either gear indices (0/1/2/3) or raw Hz (240/480/576/960).
	 * Clamp cleanly to nova_0flash_mmi's 60..576 Hz range.
	 */
	if (v <= 0)
		hz = 0;
	else if (v == 1)
		hz = 240;
	else if (v == 2)
		hz = 480;
	else if (v <= 10)
		hz = 576;
	else
		hz = (uint32_t)min(v, 576);

	nvt_mmi_set_polling_rate_hz(hz);
	return 0;
}

static int rm_tp_sensibility_write(struct rm_proc_node *node, const char *buf)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return 0;

	nvt_mmi_set_first_filter_enable(v > 0);
	return 0;
}

static int rm_tp_stability_write(struct rm_proc_node *node, const char *buf)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return 0;

	nvt_mmi_set_jitter_enable(v > 0);
	return 0;
}

static int rm_tp_edge_write(struct rm_proc_node *node, const char *buf)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return 0;

	rm_tp_edge_mode = v;
	nvt_mmi_set_edge_rotate(rm_tp_edge_mode, rm_tp_rot_mode);
	return 0;
}

static int rm_tp_rot_write(struct rm_proc_node *node, const char *buf)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return 0;

	rm_tp_rot_mode = v;
	nvt_mmi_set_edge_rotate(rm_tp_edge_mode, rm_tp_rot_mode);
	return 0;
}

/* "Double tap screen to wake". The gesture app writes its switch here on every boot. */
static int rm_tp_wake_gesture_write(struct rm_proc_node *node, const char *buf)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return 0;

	ts_mmi_set_double_tap_wakes(v > 0);
	return 0;
}

/*
 * RedMagic's always-on clock comes back for 10 seconds on single_tap=true from the
 * platform device zte_touch (SystemUI, FingerprintUnderLcdFeature). The Novatek
 * firmware cannot tell single from double taps, so double taps are sent as that.
 */
static struct platform_device *rm_touch_pdev;

static bool rm_tp_double_tap(void)
{
	char *envp[] = { "single_tap=true", NULL };

	return !kobject_uevent_env(&rm_touch_pdev->dev.kobj, KOBJ_CHANGE, envp);
}

static struct rm_proc_node tp_nodes[] = {
	{ .name = "play_game",            .val = "0",   .on_write = rm_tp_play_game_write },
	{ .name = "tp_report_rate",       .val = "240", .on_write = rm_tp_report_rate_write },
	{ .name = "sensibility",          .val = "0",   .on_write = rm_tp_sensibility_write },
	{ .name = "follow_hand_level",    .val = "0",   .on_write = NULL },
	{ .name = "stability_level",      .val = "0",   .on_write = rm_tp_stability_write },
	{ .name = "edge_report_limit",    .val = "0",   .on_write = rm_tp_edge_write },
	{ .name = "rotation_limit_level", .val = "0",   .on_write = rm_tp_rot_write },
	{ .name = "wake_gesture",         .val = "1",   .on_write = rm_tp_wake_gesture_write },
	{ .name = "single_tap",           .val = "0",   .on_write = NULL },
	{ .name = "fake_sleep",           .val = "0",   .on_write = NULL },
	{ .name = "glass_protector_mode", .val = "0",   .on_write = NULL },
	{ .name = "screen_off_awake",     .val = "0",   .on_write = NULL },
};

/* =========================================================================
 * 2. /proc/driver/lcd_* display compatibility nodes
 * ========================================================================= */

static struct rm_proc_node lcd_nodes[] = {
	{ .name = "driver/lcd_thermal_max_brightness", .val = "4095" },
	{ .name = "driver/lcd_bl_limit",               .val = "4095" },
	{ .name = "driver/lcd_acl",                    .val = "0" },
	{ .name = "driver/lcd_aod_bl",                 .val = "0" },
	{ .name = "driver/lcd_fps",                    .val = "144" },
	{ .name = "driver/lcd_mfd_fps",                .val = "144" },
	{ .name = "driver/lcd_id",                     .val = "xpeng_nt36672e_lcd" },
	{ .name = "driver/lcd_hdr",                    .val = "0" },
	{ .name = "driver/lcd_ltm_sensor_bl",          .val = "0" },
	{ .name = "driver/lcd_gesture",                .val = "0" },
	{ .name = "driver/lcd_lp",                     .val = "0" },
	{ .name = "driver/lcd_fgp",                    .val = "0" },
	{ .name = "driver/lcd_elvdd",                  .val = "0" },
	{ .name = "driver/lcd_lspot",                  .val = "0" },
};

static int rm_proc_show(struct seq_file *m, void *v)
{
	struct rm_proc_node *node = m->private;

	mutex_lock(&rm_proc_lock);
	seq_printf(m, "%s\n", node->val);
	mutex_unlock(&rm_proc_lock);
	return 0;
}

static int rm_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, rm_proc_show, pde_data(inode));
}

static ssize_t rm_proc_write(struct file *file, const char __user *ubuf,
			     size_t count, loff_t *ppos)
{
	struct rm_proc_node *node = pde_data(file_inode(file));
	char kbuf[64];
	size_t len = min(count, sizeof(kbuf) - 1);

	if (copy_from_user(kbuf, ubuf, len))
		return -EFAULT;
	kbuf[len] = '\0';
	strim(kbuf);

	mutex_lock(&rm_proc_lock);
	strscpy(node->val, kbuf, sizeof(node->val));
	mutex_unlock(&rm_proc_lock);

	if (node->on_write)
		node->on_write(node, kbuf);

	return count;
}

static const struct proc_ops rm_proc_ops = {
	.proc_open    = rm_proc_open,
	.proc_read    = seq_read,
	.proc_write   = rm_proc_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

/* =========================================================================
 * 3. /sys/kernel/ifas/ -> real SM8350 3-cluster cpufreq freq_qos bridge
 * ========================================================================= */

#define RM_IFAS_CLUSTERS 4
/* SM8350 (lahaina): cluster0=cpu0..3, cluster1=cpu4..6, cluster2=cpu7 */
static const int ifas_cluster_cpu[RM_IFAS_CLUSTERS] = { 0, 4, 7, -1 };

struct rm_ifas_cluster {
	struct freq_qos_request min_req;
	struct freq_qos_request max_req;
	bool qos_init;
	unsigned int min_limit;	/* as written by userspace */
	unsigned int max_limit;
};

/*
 * NX819J userspace (zte-services IFASPerf) writes these limits in MHz and resets them to 9999 (no
 * maximum) and 0 (no minimum). Values too big to be MHz are taken as kHz.
 */
#define IFAS_NO_LIMIT_MHZ	9999
#define IFAS_MIN_KHZ_VALUE	100000

static s32 ifas_limit_to_khz(unsigned int limit, bool is_max)
{
	if (!limit)
		return is_max ? FREQ_QOS_MAX_DEFAULT_VALUE : FREQ_QOS_MIN_DEFAULT_VALUE;
	if (limit >= IFAS_MIN_KHZ_VALUE)
		return min_t(unsigned int, limit, FREQ_QOS_MAX_DEFAULT_VALUE);
	if (is_max && limit >= IFAS_NO_LIMIT_MHZ)
		return FREQ_QOS_MAX_DEFAULT_VALUE;
	/* 1804 MHz has to allow the 1804800 kHz step as a maximum, and pick it as a minimum. */
	return limit * 1000 + (is_max ? 999 : 0);
}

static DEFINE_MUTEX(ifas_lock);
static struct kobject *ifas_kobj;
static struct rm_ifas_cluster ifas_clusters[RM_IFAS_CLUSTERS];

static void ifas_ensure_qos(int idx)
{
	struct cpufreq_policy *pol;
	int cpu = ifas_cluster_cpu[idx];

	if (cpu < 0 || ifas_clusters[idx].qos_init)
		return;

	pol = cpufreq_cpu_get(cpu);
	if (!pol)
		return;

	if (!freq_qos_add_request(&pol->constraints, &ifas_clusters[idx].min_req,
				  FREQ_QOS_MIN, FREQ_QOS_MIN_DEFAULT_VALUE)) {
		if (!freq_qos_add_request(&pol->constraints, &ifas_clusters[idx].max_req,
					  FREQ_QOS_MAX, FREQ_QOS_MAX_DEFAULT_VALUE)) {
			ifas_clusters[idx].qos_init = true;
		} else {
			freq_qos_remove_request(&ifas_clusters[idx].min_req);
		}
	}
	cpufreq_cpu_put(pol);
}

static ssize_t ifas_set_freq(int idx, bool is_max, const char *buf, size_t count)
{
	unsigned int limit = 0;

	if (kstrtouint(buf, 0, &limit) < 0)
		return -EINVAL;

	mutex_lock(&ifas_lock);
	if (is_max)
		ifas_clusters[idx].max_limit = limit;
	else
		ifas_clusters[idx].min_limit = limit;

	ifas_ensure_qos(idx);
	if (ifas_clusters[idx].qos_init) {
		freq_qos_update_request(is_max ? &ifas_clusters[idx].max_req :
						 &ifas_clusters[idx].min_req,
					ifas_limit_to_khz(limit, is_max));
	}
	mutex_unlock(&ifas_lock);
	return count;
}

#define DEFINE_IFAS_CLUSTER_ATTRS(_n)						\
static ssize_t cpu_min_freq_limit_cluster##_n##_show(struct kobject *k,		\
		struct kobj_attribute *a, char *buf)				\
{										\
	return scnprintf(buf, PAGE_SIZE, "%u\n", ifas_clusters[_n].min_limit);	\
}										\
static ssize_t cpu_min_freq_limit_cluster##_n##_store(struct kobject *k,	\
		struct kobj_attribute *a, const char *buf, size_t count)	\
{										\
	return ifas_set_freq(_n, false, buf, count);				\
}										\
static struct kobj_attribute ifas_min_##_n =					\
	__ATTR(cpu_min_freq_limit_cluster##_n, 0664,				\
	       cpu_min_freq_limit_cluster##_n##_show,				\
	       cpu_min_freq_limit_cluster##_n##_store);				\
static ssize_t cpu_max_freq_limit_cluster##_n##_show(struct kobject *k,		\
		struct kobj_attribute *a, char *buf)				\
{										\
	return scnprintf(buf, PAGE_SIZE, "%u\n", ifas_clusters[_n].max_limit);	\
}										\
static ssize_t cpu_max_freq_limit_cluster##_n##_store(struct kobject *k,	\
		struct kobj_attribute *a, const char *buf, size_t count)	\
{										\
	return ifas_set_freq(_n, true, buf, count);				\
}										\
static struct kobj_attribute ifas_max_##_n =					\
	__ATTR(cpu_max_freq_limit_cluster##_n, 0664,				\
	       cpu_max_freq_limit_cluster##_n##_show,				\
	       cpu_max_freq_limit_cluster##_n##_store)

DEFINE_IFAS_CLUSTER_ATTRS(0);
DEFINE_IFAS_CLUSTER_ATTRS(1);
DEFINE_IFAS_CLUSTER_ATTRS(2);
DEFINE_IFAS_CLUSTER_ATTRS(3);

/*
 * RedMagic's game profiles name their sensors by thermal zone number, but xpeng's zone numbers change
 * from boot to boot. These files find the sensors by name (millidegrees, like a zone's own temp file).
 */
static int rm_zone_temp(const char *name, int *temp)
{
	struct thermal_zone_device *tz = thermal_zone_get_zone_by_name(name);

	return IS_ERR(tz) ? PTR_ERR(tz) : thermal_zone_get_temp(tz, temp);
}

/* Back cover estimate: sensors and weights of BACK_TEMP in thermal-engine-xpeng-*.conf */
static const struct {
	const char *zone;
	int weight;
} rm_skin_sensors[] = {
	{ "camera-therm-usr", 42 },
	{ "rear-cam-therm-usr", 37 },
	{ "conn-therm-usr", 21 },
};

static ssize_t skin_temp_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	int i, rc, temp, sum = 0;

	for (i = 0; i < ARRAY_SIZE(rm_skin_sensors); i++) {
		rc = rm_zone_temp(rm_skin_sensors[i].zone, &temp);
		if (rc)
			return rc;
		sum += temp * rm_skin_sensors[i].weight;
	}
	return sysfs_emit(buf, "%d\n", sum / 100);
}
static struct kobj_attribute ifas_skin_temp = __ATTR_RO(skin_temp);

#define DEFINE_IFAS_TEMP(_name, _zone)						\
static ssize_t _name##_show(struct kobject *k, struct kobj_attribute *a, char *buf) \
{										\
	int temp, rc = rm_zone_temp(_zone, &temp);				\
										\
	return rc ? rc : sysfs_emit(buf, "%d\n", temp);				\
}										\
static struct kobj_attribute ifas_##_name = __ATTR_RO(_name)

DEFINE_IFAS_TEMP(xo_temp, "xo-therm-usr");
DEFINE_IFAS_TEMP(cpu4_temp, "cpu-1-0-usr");
DEFINE_IFAS_TEMP(cpu7_temp, "cpu-1-3-usr");

/*
 * Written by the active game profile, read (with poll) by vendor.xpeng.gpuprofile-service, which switches
 * thermal-engine: 0 default, 1 cool, 2 balanced, 3 gaming, 4 performance.
 */
#define RM_THERMAL_PROFILES 5
static int ifas_thermal_profile;

static ssize_t thermal_profile_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return sysfs_emit(buf, "%d\n", READ_ONCE(ifas_thermal_profile));
}

static ssize_t thermal_profile_store(struct kobject *k, struct kobj_attribute *a,
				     const char *buf, size_t count)
{
	int profile, rc = kstrtoint(buf, 10, &profile);

	if (rc)
		return rc;
	if (profile < 0 || profile >= RM_THERMAL_PROFILES)
		return -EINVAL;
	if (xchg(&ifas_thermal_profile, profile) != profile)
		sysfs_notify(k, NULL, a->attr.name);
	return count;
}
static struct kobj_attribute ifas_thermal_profile_attr = __ATTR_RW(thermal_profile);

static struct attribute *ifas_attrs[] = {
	&ifas_min_0.attr, &ifas_max_0.attr,
	&ifas_min_1.attr, &ifas_max_1.attr,
	&ifas_min_2.attr, &ifas_max_2.attr,
	&ifas_min_3.attr, &ifas_max_3.attr,
	&ifas_skin_temp.attr, &ifas_xo_temp.attr,
	&ifas_cpu4_temp.attr, &ifas_cpu7_temp.attr,
	&ifas_thermal_profile_attr.attr,
	NULL,
};
static const struct attribute_group ifas_attr_group = { .attrs = ifas_attrs };

/* =========================================================================
 * 4. Generic stateful kobj string attributes (/sys/nbia, /sys/zte, /sys/nubia_hw_version)
 * ========================================================================= */

struct rm_kobj_str_attr {
	struct kobj_attribute kattr;
	char val[128];
};

static DEFINE_MUTEX(rm_str_lock);

static ssize_t rm_str_show(struct kobject *kobj, struct kobj_attribute *attr,
			   char *buf)
{
	struct rm_kobj_str_attr *a = container_of(attr, struct rm_kobj_str_attr, kattr);
	ssize_t n;

	mutex_lock(&rm_str_lock);
	n = scnprintf(buf, PAGE_SIZE, "%s\n", a->val);
	mutex_unlock(&rm_str_lock);
	return n;
}

static ssize_t rm_str_store(struct kobject *kobj, struct kobj_attribute *attr,
			    const char *buf, size_t count)
{
	struct rm_kobj_str_attr *a = container_of(attr, struct rm_kobj_str_attr, kattr);
	size_t len = min(count, sizeof(a->val) - 1);

	mutex_lock(&rm_str_lock);
	memcpy(a->val, buf, len);
	a->val[len] = '\0';
	strim(a->val);
	mutex_unlock(&rm_str_lock);
	return count;
}

#define DEFINE_RM_STR_ATTR(_sym, _name, _init)				\
static struct rm_kobj_str_attr _sym = {					\
	.kattr = __ATTR(_name, 0664, rm_str_show, rm_str_store),	\
	.val = _init,							\
}

/* /sys/nbia/ */
static struct kobject *nbia_kobj;
DEFINE_RM_STR_ATTR(nbia_render_tid,     sched_nbia_render_tid_array, "");
DEFINE_RM_STR_ATTR(nbia_loaded_tid,     sched_nbia_loaded_tid,       "0");
DEFINE_RM_STR_ATTR(nbia_prio_info,      sched_prio_adjusted_info,    "0");
DEFINE_RM_STR_ATTR(nbia_affinity,       sched_affinity_ctrl,         "0");
DEFINE_RM_STR_ATTR(nbia_upmigrate,      sched_early_upmigrate,       "0");
DEFINE_RM_STR_ATTR(nbia_downmigrate,    sched_early_downmigrate,     "0");
DEFINE_RM_STR_ATTR(nbia_class_persist,  sched_class_persisted,       "0");

static struct attribute *nbia_attrs[] = {
	&nbia_render_tid.kattr.attr,
	&nbia_loaded_tid.kattr.attr,
	&nbia_prio_info.kattr.attr,
	&nbia_affinity.kattr.attr,
	&nbia_upmigrate.kattr.attr,
	&nbia_downmigrate.kattr.attr,
	&nbia_class_persist.kattr.attr,
	NULL,
};
static const struct attribute_group nbia_attr_group = { .attrs = nbia_attrs };

/* /sys/zte/throttle_boost */
static struct kobject *zte_kobj;
DEFINE_RM_STR_ATTR(zte_throttle_boost, throttle_boost, "0");

static struct attribute *zte_attrs[] = {
	&zte_throttle_boost.kattr.attr,
	NULL,
};
static const struct attribute_group zte_attr_group = { .attrs = zte_attrs };

/* /sys/nubia_hw_version/ */
static struct kobject *hwver_kobj;
DEFINE_RM_STR_ATTR(hwver_hw,  hw_version,  "xpeng_rm12");
DEFINE_RM_STR_ATTR(hwver_pcb, pcb_version, "MB_A");
DEFINE_RM_STR_ATTR(hwver_rf,  rf_version,  "GLOBAL");

static struct attribute *hwver_attrs[] = {
	&hwver_hw.kattr.attr,
	&hwver_pcb.kattr.attr,
	&hwver_rf.kattr.attr,
	NULL,
};
static const struct attribute_group hwver_attr_group = { .attrs = hwver_attrs };

/* =========================================================================
 * 5. Virtual Cooling Fan (/sys/kernel/fan/)
 * ========================================================================= */

static struct kobject *fan_kobj;
static int rm_fan_enable;
static int rm_fan_level = 1;

static ssize_t fan_enable_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", rm_fan_enable);
}

static ssize_t fan_enable_store(struct kobject *k, struct kobj_attribute *a,
				const char *buf, size_t count)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return -EINVAL;
	rm_fan_enable = !!v;
	return count;
}

static ssize_t fan_speed_level_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", rm_fan_level);
}

static ssize_t fan_speed_level_store(struct kobject *k, struct kobj_attribute *a,
				     const char *buf, size_t count)
{
	int v = 0;

	if (kstrtoint(buf, 0, &v) < 0)
		return -EINVAL;
	rm_fan_level = clamp(v, 0, 5);
	rm_fan_enable = (rm_fan_level > 0) ? 1 : 0;
	return count;
}

static ssize_t fan_speed_count_show(struct kobject *k, struct kobj_attribute *a, char *buf)
{
	static const int rpm_table[6] = { 0, 12000, 14500, 17000, 19500, 22000 };
	int rpm = rm_fan_enable ? rpm_table[clamp(rm_fan_level, 0, 5)] : 0;

	return scnprintf(buf, PAGE_SIZE, "%d\n", rpm);
}

static struct kobj_attribute fan_enable_attr =
	__ATTR(fan_enable, 0664, fan_enable_show, fan_enable_store);
static struct kobj_attribute fan_level_attr =
	__ATTR(fan_speed_level, 0664, fan_speed_level_show, fan_speed_level_store);
static struct kobj_attribute fan_count_attr =
	__ATTR(fan_speed_count, 0444, fan_speed_count_show, NULL);

static struct attribute *fan_attrs[] = {
	&fan_enable_attr.attr,
	&fan_level_attr.attr,
	&fan_count_attr.attr,
	NULL,
};
static const struct attribute_group fan_attr_group = { .attrs = fan_attrs };

/* =========================================================================
 * 6. Virtual LEDs & Capacitive Shoulder Triggers (/sys/class/leds/)
 * ========================================================================= */

struct rm_dev_str_attr {
	struct device_attribute dattr;
	char val[64];
};

static ssize_t rm_dev_str_show(struct device *dev, struct device_attribute *attr,
			       char *buf)
{
	struct rm_dev_str_attr *a = container_of(attr, struct rm_dev_str_attr, dattr);
	ssize_t n;

	mutex_lock(&rm_str_lock);
	n = scnprintf(buf, PAGE_SIZE, "%s\n", a->val);
	mutex_unlock(&rm_str_lock);
	return n;
}

static ssize_t rm_dev_str_store(struct device *dev, struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct rm_dev_str_attr *a = container_of(attr, struct rm_dev_str_attr, dattr);
	size_t len = min(count, sizeof(a->val) - 1);

	mutex_lock(&rm_str_lock);
	memcpy(a->val, buf, len);
	a->val[len] = '\0';
	strim(a->val);
	mutex_unlock(&rm_str_lock);
	return count;
}

#define DEFINE_RM_DEV_ATTR(_sym, _name, _init)				\
static struct rm_dev_str_attr _sym = {					\
	.dattr = __ATTR(_name, 0664, rm_dev_str_show, rm_dev_str_store),\
	.val = _init,							\
}

static void rm_led_set(struct led_classdev *cdev, enum led_brightness b)
{
	cdev->brightness = b;
}

/* aw22xxx_led */
DEFINE_RM_DEV_ATTR(aw_effect, effect, "0");
DEFINE_RM_DEV_ATTR(aw_imax,   imax,   "0");
DEFINE_RM_DEV_ATTR(aw_cfg,    cfg,    "0");
DEFINE_RM_DEV_ATTR(aw_hwen,   hwen,   "0");
static struct attribute *aw22xxx_attrs[] = {
	&aw_effect.dattr.attr, &aw_imax.dattr.attr,
	&aw_cfg.dattr.attr,    &aw_hwen.dattr.attr, NULL,
};
ATTRIBUTE_GROUPS(aw22xxx);

/* cs_press_0 / cs_press_1 */
DEFINE_RM_DEV_ATTR(cs0_algo,  algorithm_parameter,  "0");
DEFINE_RM_DEV_ATTR(cs0_efr,   extreme_frame_rate,   "0");
DEFINE_RM_DEV_ATTR(cs0_hls,   heavy_light_separate, "0");
DEFINE_RM_DEV_ATTR(cs0_mode,  key_mode,             "0");
DEFINE_RM_DEV_ATTR(cs0_press, pressure_report,      "0");
static struct attribute *cs0_attrs[] = {
	&cs0_algo.dattr.attr, &cs0_efr.dattr.attr, &cs0_hls.dattr.attr,
	&cs0_mode.dattr.attr, &cs0_press.dattr.attr, NULL,
};
ATTRIBUTE_GROUPS(cs0);

DEFINE_RM_DEV_ATTR(cs1_algo,  algorithm_parameter,  "0");
DEFINE_RM_DEV_ATTR(cs1_efr,   extreme_frame_rate,   "0");
DEFINE_RM_DEV_ATTR(cs1_hls,   heavy_light_separate, "0");
DEFINE_RM_DEV_ATTR(cs1_mode,  key_mode,             "0");
DEFINE_RM_DEV_ATTR(cs1_press, pressure_report,      "0");
static struct attribute *cs1_attrs[] = {
	&cs1_algo.dattr.attr, &cs1_efr.dattr.attr, &cs1_hls.dattr.attr,
	&cs1_mode.dattr.attr, &cs1_press.dattr.attr, NULL,
};
ATTRIBUTE_GROUPS(cs1);

/* sar0, sar1, skey0, skey1 */
#define DEFINE_SAR_LED(_id)						\
DEFINE_RM_DEV_ATTR(_id##_mode, mode_operation, "0");			\
DEFINE_RM_DEV_ATTR(_id##_sens, sensy_config,   "0");			\
static struct attribute *_id##_attrs[] = {				\
	&_id##_mode.dattr.attr, &_id##_sens.dattr.attr, NULL,		\
};									\
ATTRIBUTE_GROUPS(_id)

DEFINE_SAR_LED(sar0);
DEFINE_SAR_LED(sar1);
DEFINE_SAR_LED(skey0);
DEFINE_SAR_LED(skey1);

static struct led_classdev rm_leds[] = {
	{ .name = "aw22xxx_led", .brightness_set = rm_led_set, .groups = aw22xxx_groups },
	{ .name = "cs_press_0",  .brightness_set = rm_led_set, .groups = cs0_groups },
	{ .name = "cs_press_1",  .brightness_set = rm_led_set, .groups = cs1_groups },
	{ .name = "sar0",        .brightness_set = rm_led_set, .groups = sar0_groups },
	{ .name = "sar1",        .brightness_set = rm_led_set, .groups = sar1_groups },
	{ .name = "skey0",       .brightness_set = rm_led_set, .groups = skey0_groups },
	{ .name = "skey1",       .brightness_set = rm_led_set, .groups = skey1_groups },
};
static bool rm_led_registered[ARRAY_SIZE(rm_leds)];

/* =========================================================================
 * 7. /sys/class/zte_power_supply/zte_battery/
 * ========================================================================= */

static struct class *zte_psy_class;
static struct device *zte_batt_dev;
DEFINE_RM_DEV_ATTR(zte_batt_cycle, cycle_count_zbl, "1");
DEFINE_RM_DEV_ATTR(zte_batt_id,    battery_id,      "xpeng_4500");

static struct attribute *zte_batt_attrs[] = {
	&zte_batt_cycle.dattr.attr,
	&zte_batt_id.dattr.attr,
	NULL,
};
ATTRIBUTE_GROUPS(zte_batt);

/* =========================================================================
 * Module init / exit
 * ========================================================================= */

static int __init xpeng_redmagic_init(void)
{
	int i, rc;

	/* 1. Wire Charge Separation & fast-charge rate -> mmi_charger */
	qti_bc_register_bypass_ops(mmi_charger_set_bypass_charging,
				   mmi_charger_get_bypass_charging);
	qti_bc_register_oem_chg_type_op(rm_get_oem_charger_type);

	/* 2. /proc/touchscreen/ */
	tp_proc_dir = proc_mkdir("touchscreen", NULL);
	if (tp_proc_dir) {
		for (i = 0; i < ARRAY_SIZE(tp_nodes); i++)
			proc_create_data(tp_nodes[i].name, 0666, tp_proc_dir,
					 &rm_proc_ops, &tp_nodes[i]);
	}

	rm_touch_pdev = platform_device_register_simple("zte_touch", PLATFORM_DEVID_NONE,
							NULL, 0);
	if (IS_ERR(rm_touch_pdev)) {
		pr_warn("xpeng_redmagic: no zte_touch: %ld\n", PTR_ERR(rm_touch_pdev));
		rm_touch_pdev = NULL;
	} else {
		ts_mmi_set_double_tap_hook(rm_tp_double_tap);
	}

	/* 3. /proc/driver/lcd_* */
	for (i = 0; i < ARRAY_SIZE(lcd_nodes); i++)
		proc_create_data(lcd_nodes[i].name, 0666, NULL,
				 &rm_proc_ops, &lcd_nodes[i]);

	/* 4. /sys/kernel/ifas/ */
	ifas_kobj = kobject_create_and_add("ifas", kernel_kobj);
	if (ifas_kobj) {
		rc = sysfs_create_group(ifas_kobj, &ifas_attr_group);
		if (rc)
			pr_warn("xpeng_redmagic: ifas sysfs failed: %d\n", rc);
	}

	/* 5. /sys/nbia/, /sys/zte/, /sys/nubia_hw_version/, /sys/kernel/fan/ */
	nbia_kobj = kobject_create_and_add("nbia", NULL);
	if (nbia_kobj)
		(void)sysfs_create_group(nbia_kobj, &nbia_attr_group);

	zte_kobj = kobject_create_and_add("zte", NULL);
	if (zte_kobj)
		(void)sysfs_create_group(zte_kobj, &zte_attr_group);

	hwver_kobj = kobject_create_and_add("nubia_hw_version", NULL);
	if (hwver_kobj)
		(void)sysfs_create_group(hwver_kobj, &hwver_attr_group);

	fan_kobj = kobject_create_and_add("fan", kernel_kobj);
	if (fan_kobj)
		(void)sysfs_create_group(fan_kobj, &fan_attr_group);

	/* 6. Virtual LEDs / triggers */
	for (i = 0; i < ARRAY_SIZE(rm_leds); i++) {
		if (!led_classdev_register(NULL, &rm_leds[i]))
			rm_led_registered[i] = true;
	}

	/* 7. /sys/class/zte_power_supply/zte_battery */
	zte_psy_class = class_create("zte_power_supply");
	if (!IS_ERR(zte_psy_class)) {
		zte_batt_dev = device_create_with_groups(zte_psy_class, NULL,
							 MKDEV(0, 0), NULL,
							 zte_batt_groups,
							 "zte_battery");
		if (IS_ERR(zte_batt_dev))
			zte_batt_dev = NULL;
	} else {
		zte_psy_class = NULL;
	}

	pr_info("xpeng_redmagic: RedMagic OS 12 hardware bridge initialized\n");
	return 0;
}

static void __exit xpeng_redmagic_exit(void)
{
	int i;

	qti_bc_unregister_bypass_ops();

	if (zte_batt_dev && zte_psy_class)
		device_unregister(zte_batt_dev);
	if (zte_psy_class)
		class_destroy(zte_psy_class);

	for (i = 0; i < ARRAY_SIZE(rm_leds); i++) {
		if (rm_led_registered[i])
			led_classdev_unregister(&rm_leds[i]);
	}

	if (fan_kobj) {
		sysfs_remove_group(fan_kobj, &fan_attr_group);
		kobject_put(fan_kobj);
	}
	if (hwver_kobj) {
		sysfs_remove_group(hwver_kobj, &hwver_attr_group);
		kobject_put(hwver_kobj);
	}
	if (zte_kobj) {
		sysfs_remove_group(zte_kobj, &zte_attr_group);
		kobject_put(zte_kobj);
	}
	if (nbia_kobj) {
		sysfs_remove_group(nbia_kobj, &nbia_attr_group);
		kobject_put(nbia_kobj);
	}

	mutex_lock(&ifas_lock);
	for (i = 0; i < RM_IFAS_CLUSTERS; i++) {
		if (ifas_clusters[i].qos_init) {
			freq_qos_remove_request(&ifas_clusters[i].min_req);
			freq_qos_remove_request(&ifas_clusters[i].max_req);
			ifas_clusters[i].qos_init = false;
		}
	}
	mutex_unlock(&ifas_lock);
	if (ifas_kobj) {
		sysfs_remove_group(ifas_kobj, &ifas_attr_group);
		kobject_put(ifas_kobj);
	}

	for (i = 0; i < ARRAY_SIZE(lcd_nodes); i++)
		remove_proc_entry(lcd_nodes[i].name, NULL);

	if (rm_touch_pdev) {
		ts_mmi_set_double_tap_hook(NULL);
		platform_device_unregister(rm_touch_pdev);
	}
	if (tp_proc_dir)
		remove_proc_subtree("touchscreen", NULL);

	qti_bc_unregister_oem_chg_type_op();
	qti_bc_unregister_bypass_ops();
}

module_init(xpeng_redmagic_init);
module_exit(xpeng_redmagic_exit);

MODULE_DESCRIPTION("RedMagic OS 12 hardware & compatibility bridge for xpeng");
MODULE_LICENSE("GPL");
