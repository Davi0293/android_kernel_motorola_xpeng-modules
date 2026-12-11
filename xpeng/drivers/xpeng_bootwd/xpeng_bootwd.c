// SPDX-License-Identifier: GPL-2.0
/*
 * xpeng 6.6 bring-up: boot watchdog for unattended M3 runs (no keys pressed).
 * 6.6 module port of the 5.10 hang guard timeout (block/xpeng_m3.c ->
 * block/xpeng_guard.c, vmlinux, removed 2026-10-30; design in
 * port-notes/m3/PLAN-M3.md §1 Layer 3 and §2 item 2). Only the timeout part:
 * the 5.10 write guard is not needed (6.6 M3 uses test partitions).
 *
 * Armed only on a NORMAL boot: /chosen/bootargs (what ABL passes; header v3
 * puts androidboot.* there) contains androidboot.force_normal_boot=1. In the
 * recovery boot it only prints one line (module param force=1 arms it there,
 * for the pre-test of the escape paths).
 *
 * When armed:
 *  1. prearm (default 1): restart_reason := recovery (0x01) at once, through
 *     the same nvmem cell qcom-reboot-reason writes for "reboot recovery"
 *     (DT reboot_reason node, cell "restart_reason" = pmk8350 SDAM
 *     restart@48 bits <1 7>). From then on every reset of this boot that does
 *     not set its own reason (panic, kernel_restart(NULL), sysrq-b, a plain
 *     `reboot`) comes back in recovery on the same slot. Done in process
 *     context, so no SPMI write is needed in the panic path.
 *  2. timer: timeout_s (insmod/cmdline xpeng_bootwd.timeout_s=, default 300;
 *     counted from module load) -> pr_emerg marker, D-state task dump, sync
 *     (bounded wait), restart_reason := recovery, fallback timer, then
 *     kernel_restart("recovery") (or panic() with panic_on_timeout=1: the
 *     M2-proven warm panic reset keeps pstore dmesg-ramoops).
 *     echo 0 > /sys/module/xpeng_bootwd/parameters/timeout_s cancels it;
 *     echo N re-arms it for N s from now.
 *  3. panic notifier (priority INT_MAX - 1, right after the Moto
 *     extra_restart_reason one): if the reason is not known to be recovery
 *     any more (prearm failed, clear_reason was written, or a reboot with
 *     another reason started), write it now (panic_write=1). It only writes
 *     the reason; the reset itself stays with the restart handlers:
 *     qcom-reboot-reason 255, xpeng_warm_reset 200 (warm PS_HOLD, keeps
 *     pstore), PSCI 129. No restart handler is registered here.
 *  4. reboot notifier (priority 0, after qcom-reboot-reason 255): starts a
 *     fallback timer (fallback_s, default 60) that calls emergency_restart()
 *     if kernel_restart() hangs (device_shutdown() of a stuck driver). The
 *     reset reason is already in the SDAM by then.
 *
 * clear_reason (write 1): restart_reason := 0, so the next plain reboot boots
 * Android normally again (the timer is not touched).
 * state (read): one line for the host scripts.
 *
 * init never fails (a failed first-stage insmod would stop the boot).
 */
#include <linux/completion.h>
#include <linux/ctype.h>
#include <linux/delay.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/nvmem-consumer.h>
#include <linux/of.h>
#include <linux/panic_notifier.h>
#include <linux/reboot.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/suspend.h>
#include <linux/timer.h>
#include <linux/workqueue.h>

#define BOOTWD "xpeng_bootwd: "
#define BOOTWD_DEFAULT_TIMEOUT	300
#define REASON_RECOVERY		0x01	/* qcom-reboot-reason reasons[] "recovery" */
#define REASON_NONE		0x00
#define CELL_RETRIES		120	/* x 1 s, provider not bound yet */
#define MAX_DSTATE_DUMP		64

static DEFINE_MUTEX(bootwd_lock);
static bool inited;		/* module_init done (param handlers run before it at insmod) */
static bool armed;		/* normal boot (or force=1): hooks registered */
static int timeout_s = -1;	/* -1: not given at insmod -> bootargs -> default */
static unsigned long deadline;	/* jiffies when the timer fires (if pending) */
static struct nvmem_cell *rr_cell;
static int cell_err = -EAGAIN;
static int cell_tries;
static bool reason_recovery;	/* restart_reason known to hold recovery */
static int last_reason = -1;	/* value read back before the first write */

static bool force;
module_param(force, bool, 0444);
MODULE_PARM_DESC(force, "arm without androidboot.force_normal_boot=1 (escape-path pre-test in recovery)");

static bool prearm = true;
module_param(prearm, bool, 0444);
MODULE_PARM_DESC(prearm, "write restart_reason=recovery as soon as armed (default 1)");

static bool panic_write = true;
module_param(panic_write, bool, 0644);
MODULE_PARM_DESC(panic_write, "on panic, write restart_reason=recovery if not already set (default 1)");

static bool panic_on_timeout;
module_param(panic_on_timeout, bool, 0644);
MODULE_PARM_DESC(panic_on_timeout, "timeout action: panic() instead of kernel_restart(\"recovery\") (default 0)");

static bool dump_tasks = true;
module_param(dump_tasks, bool, 0644);
MODULE_PARM_DESC(dump_tasks, "dump D-state tasks before the timeout restart (default 1)");

static unsigned int sync_ms = 5000;
module_param(sync_ms, uint, 0644);
MODULE_PARM_DESC(sync_ms, "max wait for the filesystem sync before the timeout restart (ms, default 5000)");

static unsigned int fallback_s = 60;
module_param(fallback_s, uint, 0644);
MODULE_PARM_DESC(fallback_s, "emergency_restart() if a reboot has not reset the SoC after this many s (0 = off, default 60)");

static void bootwd_fire(struct work_struct *w);
static DECLARE_DELAYED_WORK(bootwd_work, bootwd_fire);
static void bootwd_cell_retry(struct work_struct *w);
static DECLARE_DELAYED_WORK(cell_work, bootwd_cell_retry);

/* ---- restart_reason cell (process context only, except the panic path) ---- */

static int bootwd_get_cell(void)
{
	struct device_node *np;
	struct nvmem_cell *cell;

	if (rr_cell)
		return 0;
	np = of_find_compatible_node(NULL, NULL, "qcom,reboot-reason");
	if (!np)
		return -ENODEV;
	cell = of_nvmem_cell_get(np, "restart_reason");
	of_node_put(np);
	if (IS_ERR(cell))
		return PTR_ERR(cell);
	rr_cell = cell;
	return 0;
}

static int bootwd_read_reason(void)
{
	size_t len = 0;
	u8 *buf;
	int v;

	if (!rr_cell)
		return -ENODEV;
	buf = nvmem_cell_read(rr_cell, &len);
	if (IS_ERR(buf))
		return PTR_ERR(buf);
	v = len ? buf[0] : -EIO;
	kfree(buf);
	return v;
}

static int bootwd_write_reason(u8 val)
{
	int ret;

	if (!rr_cell)
		return -ENODEV;
	ret = nvmem_cell_write(rr_cell, &val, sizeof(val));
	if (ret < 0)
		return ret;
	WRITE_ONCE(reason_recovery, val == REASON_RECOVERY);
	return 0;
}

static void bootwd_prearm(void)
{
	int ret;

	if (!prearm || !rr_cell)
		return;
	last_reason = bootwd_read_reason();
	ret = bootwd_write_reason(REASON_RECOVERY);
	pr_info(BOOTWD "prearm: restart_reason %d -> recovery (0x%02x): %s (%d), read back %d\n",
		last_reason, REASON_RECOVERY, ret ? "FAILED" : "ok", ret,
		bootwd_read_reason());
}

static void bootwd_cell_retry(struct work_struct *w)
{
	mutex_lock(&bootwd_lock);
	cell_err = bootwd_get_cell();
	if (!cell_err) {
		pr_info(BOOTWD "restart_reason cell found after %d s\n", cell_tries);
		bootwd_prearm();
	} else if (++cell_tries < CELL_RETRIES && cell_err == -EPROBE_DEFER) {
		schedule_delayed_work(&cell_work, HZ);
	} else {
		pr_err(BOOTWD "no restart_reason cell (%d): timeout/panic resets rely on qcom-reboot-reason alone\n",
		       cell_err);
	}
	mutex_unlock(&bootwd_lock);
}

/* ---- timeout ---- */

static void bootwd_fallback_fn(struct timer_list *t)
{
	pr_emerg("xpeng_bootwd: reboot did not reset the SoC within %u s: emergency_restart()\n",
		 fallback_s);
	emergency_restart();
}
static DEFINE_TIMER(fallback_timer, bootwd_fallback_fn);

static void bootwd_start_fallback(void)
{
	if (fallback_s && !timer_pending(&fallback_timer))
		mod_timer(&fallback_timer, jiffies + fallback_s * HZ);
}

static DECLARE_COMPLETION(sync_done);
static void bootwd_sync_fn(struct work_struct *w)
{
	ksys_sync_helper();
	complete(&sync_done);
}
static DECLARE_WORK(sync_work, bootwd_sync_fn);

static void bootwd_dump_dstate(void)
{
	struct task_struct *g, *t;
	unsigned int st;
	int n = 0;

	pr_emerg(BOOTWD "tasks in D state:\n");
	rcu_read_lock();
	for_each_process_thread(g, t) {
		st = READ_ONCE(t->__state);
		if (!(st & TASK_UNINTERRUPTIBLE) || (st & TASK_NOLOAD))
			continue;
		if (++n > MAX_DSTATE_DUMP)
			break;
		sched_show_task(t);
	}
	rcu_read_unlock();
	pr_emerg(BOOTWD "%d D-state task(s)%s\n", min(n, MAX_DSTATE_DUMP),
		 n > MAX_DSTATE_DUMP ? " (dump truncated)" : "");
}

static void bootwd_fire(struct work_struct *w)
{
	int ret;

	pr_emerg("xpeng_bootwd: TIMEOUT: no cancel within %d s of module load (uptime %llu s): %s\n",
		 timeout_s, (unsigned long long)(get_jiffies_64() - INITIAL_JIFFIES) / HZ,
		 panic_on_timeout ? "panic" : "reboot recovery");
	if (dump_tasks)
		bootwd_dump_dstate();

	reinit_completion(&sync_done);
	queue_work(system_unbound_wq, &sync_work);
	if (!wait_for_completion_timeout(&sync_done, msecs_to_jiffies(sync_ms)))
		pr_emerg(BOOTWD "sync not done after %u ms, restarting anyway\n", sync_ms);

	mutex_lock(&bootwd_lock);
	ret = bootwd_write_reason(REASON_RECOVERY);
	mutex_unlock(&bootwd_lock);
	pr_emerg(BOOTWD "restart_reason=recovery: %d\n", ret);

	bootwd_start_fallback();
	if (panic_on_timeout)
		panic("xpeng_bootwd: boot timeout (%d s)", timeout_s);
	kernel_restart("recovery");
}

/* caller holds bootwd_lock */
static void bootwd_set_timer(void)
{
	if (!armed)
		return;
	if (timeout_s > 0) {
		deadline = jiffies + (unsigned long)timeout_s * HZ;
		mod_delayed_work(system_wq, &bootwd_work, (unsigned long)timeout_s * HZ);
		pr_info(BOOTWD "armed: reboot to recovery in %d s unless cancelled (echo 0 > /sys/module/xpeng_bootwd/parameters/timeout_s)\n",
			timeout_s);
	} else {
		/* never _sync: a running bootwd_fire() does not return */
		if (cancel_delayed_work(&bootwd_work))
			pr_info(BOOTWD "timer cancelled (restart_reason stays %s)\n",
				READ_ONCE(reason_recovery) ? "recovery" : "unchanged");
		else
			pr_info(BOOTWD "timer off\n");
	}
}

static int bootwd_timeout_set(const char *val, const struct kernel_param *kp)
{
	int v, ret;

	ret = kstrtoint(val, 0, &v);
	if (ret)
		return ret;
	if (v < 0 || v > 24 * 3600)
		return -EINVAL;
	mutex_lock(&bootwd_lock);
	timeout_s = v;
	if (inited)
		bootwd_set_timer();
	mutex_unlock(&bootwd_lock);
	return 0;
}

static const struct kernel_param_ops bootwd_timeout_ops = {
	.set = bootwd_timeout_set,
	.get = param_get_int,
};
module_param_cb(timeout_s, &bootwd_timeout_ops, &timeout_s, 0644);
MODULE_PARM_DESC(timeout_s, "s from load to reboot recovery; 0 cancels, N re-arms (default: cmdline xpeng_bootwd.timeout_s= or 300)");

static int bootwd_clear_set(const char *val, const struct kernel_param *kp)
{
	bool b;
	int ret;

	ret = kstrtobool(val, &b);
	if (ret)
		return ret;
	if (!b)
		return 0;
	mutex_lock(&bootwd_lock);
	ret = bootwd_write_reason(REASON_NONE);
	mutex_unlock(&bootwd_lock);
	pr_info(BOOTWD "clear_reason: restart_reason := 0: %d\n", ret);
	return ret;
}

static const struct kernel_param_ops bootwd_clear_ops = {
	.set = bootwd_clear_set,
};
module_param_cb(clear_reason, &bootwd_clear_ops, NULL, 0200);
MODULE_PARM_DESC(clear_reason, "write 1: restart_reason := 0 (next plain reboot boots Android)");

static int bootwd_state_get(char *buf, const struct kernel_param *kp)
{
	long left = -1;
	int n;

	mutex_lock(&bootwd_lock);
	if (delayed_work_pending(&bootwd_work))
		left = max_t(long, 0, (long)(deadline - jiffies) / HZ);
	n = scnprintf(buf, PAGE_SIZE,
		      "armed=%d timeout_s=%d left_s=%ld reason_recovery=%d cell=%d prev_reason=%d\n",
		      armed, timeout_s, left, READ_ONCE(reason_recovery),
		      rr_cell ? 0 : cell_err, last_reason);
	mutex_unlock(&bootwd_lock);
	return n;
}

static const struct kernel_param_ops bootwd_state_ops = {
	.get = bootwd_state_get,
};
module_param_cb(state, &bootwd_state_ops, NULL, 0444);
MODULE_PARM_DESC(state, "status line (read only)");

/* ---- panic / reboot notifiers ---- */

static int bootwd_panic(struct notifier_block *nb, unsigned long ev, void *p)
{
	int ret;

	if (!panic_write)
		return NOTIFY_DONE;
	if (READ_ONCE(reason_recovery)) {
		pr_emerg(BOOTWD "panic: restart_reason already recovery\n");
		return NOTIFY_DONE;
	}
	/* panic context: no lock; one SPMI read-modify-write of the SDAM byte */
	ret = bootwd_write_reason(REASON_RECOVERY);
	pr_emerg(BOOTWD "panic: restart_reason=recovery: %d\n", ret);
	return NOTIFY_DONE;
}

static struct notifier_block bootwd_panic_nb = {
	.notifier_call = bootwd_panic,
	.priority = INT_MAX - 1,	/* after Moto extra_restart_reason (INT_MAX) */
};

static int bootwd_reboot(struct notifier_block *nb, unsigned long ev, void *cmd)
{
	/*
	 * Power off / halt: the prearmed restart_reason lives in a PMIC SDAM that survives power-off,
	 * and ABL honours "recovery" before off-mode charging or a normal power-on (2026-11-14: power
	 * off with the cable in came back in recovery instead of charger mode). Clear it.
	 */
	if ((ev == SYS_POWER_OFF || ev == SYS_HALT) && READ_ONCE(reason_recovery)) {
		int ret = bootwd_write_reason(REASON_NONE);

		pr_info(BOOTWD "power off: restart_reason := 0: %d\n", ret);
		return NOTIFY_DONE;
	}
	/* qcom-reboot-reason (255) has just written its own reason, if any */
	if (cmd && strcmp(cmd, "recovery"))
		WRITE_ONCE(reason_recovery, false);
	pr_info(BOOTWD "reboot (%s): fallback emergency_restart in %u s\n",
		cmd ? (char *)cmd : "-", fallback_s);
	bootwd_start_fallback();
	return NOTIFY_DONE;
}

static struct notifier_block bootwd_reboot_nb = {
	.notifier_call = bootwd_reboot,
	.priority = 0,
};

/* ---- bootargs ---- */

/* value of the last whole-word "key=" in s (NULL if absent); *len = its length */
static const char *bootwd_arg(const char *s, const char *key, size_t *len)
{
	size_t kl = strlen(key);
	const char *p = s, *v = NULL;

	while ((p = strstr(p, key))) {
		if (p == s || isspace(p[-1]))
			v = p + kl;
		p += kl;
	}
	if (v) {
		*len = 0;
		while (v[*len] && !isspace(v[*len]))
			(*len)++;
	}
	return v;
}

static int __init bootwd_init(void)
{
	const char *args = NULL, *v;
	char num[12];
	size_t len;
	bool normal = false;
	int ret, t;

	if (of_chosen)
		of_property_read_string(of_chosen, "bootargs", &args);
	if (args) {
		v = bootwd_arg(args, "androidboot.force_normal_boot=", &len);
		normal = v && len == 1 && v[0] == '1';
		/* off-mode charging also boots with force_normal_boot=1 but never reaches
		 * boot_completed: arming there sent the charging phone to recovery */
		v = bootwd_arg(args, "androidboot.mode=", &len);
		if (normal && v && len == 7 && !strncmp(v, "charger", 7)) {
			pr_info(BOOTWD "charger mode (androidboot.mode=charger)\n");
			normal = false;
		}
	}

	mutex_lock(&bootwd_lock);
	inited = true;
	if (!normal && !force) {
		pr_info(BOOTWD "%s: idle (no androidboot.force_normal_boot=1)\n",
			args ? "not a normal boot" : "no /chosen/bootargs");
		goto out;
	}

	if (timeout_s < 0) {
		timeout_s = BOOTWD_DEFAULT_TIMEOUT;
		v = args ? bootwd_arg(args, "xpeng_bootwd.timeout_s=", &len) : NULL;
		if (v && len && len < sizeof(num)) {
			memcpy(num, v, len);
			num[len] = 0;
			if (!kstrtoint(num, 0, &t) && t >= 0 && t <= 24 * 3600)
				timeout_s = t;
			else
				pr_warn(BOOTWD "bad xpeng_bootwd.timeout_s=%s, using %d\n",
					num, timeout_s);
		}
	}

	ret = atomic_notifier_chain_register(&panic_notifier_list, &bootwd_panic_nb);
	if (ret)
		pr_err(BOOTWD "panic notifier: %d\n", ret);
	ret = register_reboot_notifier(&bootwd_reboot_nb);
	if (ret)
		pr_err(BOOTWD "reboot notifier: %d\n", ret);
	armed = true;
	pr_info(BOOTWD "%s boot: armed (timeout %d s, prearm %d, panic_write %d, panic_on_timeout %d)\n",
		normal ? "normal" : "forced", timeout_s, prearm, panic_write,
		panic_on_timeout);

	cell_err = bootwd_get_cell();
	if (!cell_err)
		bootwd_prearm();
	else if (cell_err == -EPROBE_DEFER)
		schedule_delayed_work(&cell_work, HZ);
	else
		pr_err(BOOTWD "no restart_reason cell (%d): timeout/panic resets rely on qcom-reboot-reason alone\n",
		       cell_err);

	bootwd_set_timer();
out:
	mutex_unlock(&bootwd_lock);
	return 0;
}
module_init(bootwd_init);

static void __exit bootwd_exit(void)
{
	cancel_delayed_work_sync(&cell_work);
	cancel_delayed_work_sync(&bootwd_work);
	if (armed) {
		unregister_reboot_notifier(&bootwd_reboot_nb);
		atomic_notifier_chain_unregister(&panic_notifier_list, &bootwd_panic_nb);
	}
	del_timer_sync(&fallback_timer);
	flush_work(&sync_work);
	if (rr_cell)
		nvmem_cell_put(rr_cell);
	pr_info(BOOTWD "unloaded (restart_reason left as is)\n");
}
module_exit(bootwd_exit);

MODULE_DESCRIPTION("xpeng: unattended boot watchdog (timeout / panic -> recovery)");
MODULE_LICENSE("GPL v2");
