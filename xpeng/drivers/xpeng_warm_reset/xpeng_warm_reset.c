// SPDX-License-Identifier: GPL-2.0
#include <linux/arm-smccc.h>
#include <linux/delay.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/input/qpnp-power-on.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/notifier.h>
#include <linux/panic_notifier.h>
#include <linux/reboot.h>

#define XPENG_SCM_SVC_PWR			0x09
#define XPENG_SCM_PWR_IO_DEASSERT_PS_HOLD	0x02
#define XPENG_SCM_DEASSERT_PS_HOLD_FNID					\
	ARM_SMCCC_CALL_VAL(ARM_SMCCC_FAST_CALL, ARM_SMCCC_SMC_64,	\
			   ARM_SMCCC_OWNER_SIP,				\
			   (XPENG_SCM_SVC_PWR << 8) |			\
			   XPENG_SCM_PWR_IO_DEASSERT_PS_HOLD)
#define XPENG_SCM_ARGINFO_1_VAL			0x1	/* QCOM_SCM_ARGS(1) */

static bool use_scm = true;
module_param(use_scm, bool, 0444);
MODULE_PARM_DESC(use_scm, "deassert PS_HOLD through TZ first (5.10 behaviour)");

static unsigned long pshold_addr;	/* 0: TZ only (proven on 5.10) */
module_param(pshold_addr, ulong, 0444);
MODULE_PARM_DESC(pshold_addr, "MPM PS_HOLD register for an MMIO write after TZ returns (0 = off, default; 0x0c264000 is unverified)");

static void __iomem *ps_hold;
static bool in_panic;

static void xpeng_deassert_ps_hold(void)
{
	struct arm_smccc_res res;

	if (use_scm) {
		arm_smccc_smc(XPENG_SCM_DEASSERT_PS_HOLD_FNID,
			      XPENG_SCM_ARGINFO_1_VAL, 0, 0, 0, 0, 0, 0, &res);
		pr_emerg("xpeng_warm_reset: TZ deassert_ps_hold returned %ld\n",
			 (long)res.a0);
	}

	/* Fall through to the direct write in case the SCM call returns */
	if (ps_hold) {
		pr_emerg("xpeng_warm_reset: writing 0 to PS_HOLD @%#lx\n",
			 pshold_addr);
		wmb();
		__raw_writel(0, ps_hold);	/* as LOS 5.4 msm-poweroff */
	}
}

static int xpeng_warm_reset_panic(struct notifier_block *nb,
				  unsigned long event, void *ptr)
{
	in_panic = true;
	return NOTIFY_DONE;
}

static struct notifier_block xpeng_panic_nb = {
	.notifier_call = xpeng_warm_reset_panic,
	.priority = INT_MIN,
};

static int xpeng_warm_reset_restart(struct notifier_block *nb,
				    unsigned long mode, void *cmd)
{
	int rc;

	if (!in_panic || !qcom_scm_is_available())
		return NOTIFY_DONE;

	rc = qpnp_pon_system_pwr_off(PON_POWER_OFF_WARM_RESET);
	pr_emerg("xpeng_warm_reset: panic, warm reset through PS_HOLD (rc=%d)\n",
		 rc);
	if (rc)
		return NOTIFY_DONE;

	xpeng_deassert_ps_hold();
	mdelay(1000);
	pr_emerg("xpeng_warm_reset: PS_HOLD still up, falling back to PSCI\n");
	return NOTIFY_DONE;
}

/* below qcom-reboot-reason (255), above PSCI (129) */
static struct notifier_block xpeng_restart_nb = {
	.notifier_call = xpeng_warm_reset_restart,
	.priority = 200,
};

static int __init xpeng_warm_reset_init(void)
{
	int rc = qpnp_pon_system_pwr_off(PON_POWER_OFF_WARM_RESET);

	pr_info("xpeng_warm_reset: PS_HOLD set for warm reset, rc=%d\n", rc);
	if (rc)
		return rc;

	/* map now: ioremap may sleep, the restart path runs atomic */
	if (pshold_addr) {
		ps_hold = ioremap(pshold_addr, 4);
		if (!ps_hold)
			pr_warn("xpeng_warm_reset: cannot map PS_HOLD @%#lx, TZ only\n",
				pshold_addr);
	}
	pr_info("xpeng_warm_reset: deassert via %s%s\n",
		use_scm ? "TZ" : "", ps_hold ? (use_scm ? "+MMIO" : "MMIO") : "");

	atomic_notifier_chain_register(&panic_notifier_list, &xpeng_panic_nb);
	rc = register_restart_handler(&xpeng_restart_nb);
	if (rc) {
		atomic_notifier_chain_unregister(&panic_notifier_list,
						 &xpeng_panic_nb);
		if (ps_hold)
			iounmap(ps_hold);
	}
	return rc;
}
module_init(xpeng_warm_reset_init);
MODULE_DESCRIPTION("xpeng: keep DRAM across panic resets (PMIC warm PS_HOLD reset)");
MODULE_LICENSE("GPL v2");
