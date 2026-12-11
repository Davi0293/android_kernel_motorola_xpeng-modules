// SPDX-License-Identifier: GPL-2.0
/*
 * xpeng 6.6 bring-up: 6.6 port of tools/xpeng-warm-reset (5.10). Program the
 * PMIC PS_HOLD reset type to warm reset, so every later reset (panic, reboot,
 * xpeng_guard timeout) keeps DRAM and the ramoops/ramcon logs survive.
 * Load right after qpnp-power-on.
 *
 * A panic still came back as a PS_HOLD HARD_RESET (PMIC PON log), with
 * pstore empty: the PSCI SYSTEM_RESET path does not keep the warm setting.
 * So on a panic, do what msm-poweroff did: program warm reset again and
 * drop PS_HOLD ourselves, ahead of the PSCI restart handler.
 *
 * 6.6 delta: qcom_scm_deassert_ps_hold() is gone from K6 qcom_scm. The
 * deassert is done here the way LOS 5.4 msm-poweroff did it
 * (deassert_ps_hold(): SCM call, then fall through to the MMIO write):
 *  1. the same TZ call 5.10 qcom_scm_deassert_ps_hold() made: SMC64 fast,
 *     SIP, svc QCOM_SCM_SVC_PWR (0x09) cmd QCOM_SCM_PWR_IO_DEASSERT_PS_HOLD
 *     (0x02), x0=0xC2000902 x1=arginfo(1 arg)=1 x2=0 (use_scm=1, default);
 *  2. optional (pshold_addr=<addr>, default 0 = off): if TZ returns, write 0
 *     to an MPM PS_HOLD register as K6 msm-poweroff.c does.
 *     Off by default (M1 review, 6.6/port-notes/m1/review.md): no lahaina /
 *     SM8350 DT has a qcom,pshold node (0x0c264000 is only inferred from
 *     sm6150/sm8150), and a raw write to an IPA that Gunyah does not map or
 *     the XPU protects aborts inside the panic restart path -> nested panic
 *     -> panic_smp_self_stop() = a hang instead of the PSCI fallback below.
 *     Opt in only to test the address (e.g. pshold_addr=0x0c264000).
 * Everything else is unchanged from the 5.10 tool.
 */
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

/* K5 drivers/firmware/qcom_scm.h:129,131 and qcom_scm-smc.c call layout */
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
