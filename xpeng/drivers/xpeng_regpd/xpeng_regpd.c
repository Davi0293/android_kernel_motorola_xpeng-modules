// SPDX-License-Identifier: GPL-2.0-only
/*
 * xpeng_regpd: a generic power domain backed by a regulator.
 *
 * The lahaina clock stack models the GPU GDSCs as regulators (qcom,gdsc), with the CX/MX/GFX rail votes behind
 * them. The in-tree drm/msm GMU driver wants them as power domains ("cx", "gx"). This provider bridges the two,
 * so the GMU driver stays unmodified:
 *
 *	gpu_cx_pd: power-domain-cx { compatible = "xpeng,regulator-pd"; #power-domain-cells = <0>;
 *				     pd-supply = <&gpu_cc_cx_gdsc>; };
 *	gpu_gx_pd: power-domain-gx { ...; pd-supply = <&gpu_cc_gx_gdsc>; xpeng,force-off-only; };
 *
 * xpeng,force-off-only: the GMU firmware owns this GDSC (GX). Power-on does nothing (upstream
 * gdsc_gx_do_nothing_enable); power-off collapses a GDSC the GMU left on, in hardware, as upstream gdsc_disable /
 * downstream gdsc_disable do: SW_COLLAPSE in GDSCR, poll PWR_ON clear, then GMEM_CLAMP_IO in the GX domain
 * register. Needs reg = <GDSCR 4>, <domain register 4> (reg-names "gdscr", "domain").
 * (The first version took and dropped a regulator reference instead. The qcom,gdsc regulator reports its
 * software state, never enabled here, so that was a no-op: drm/msm recovery then switched CX off under a
 * powered GX, and the phone hard-reset. 2026-11-15.)
 *
 * Optional reg-names "gdscr" on a normal domain: after power-off the hardware state is checked and a GDSC that
 * stayed on (another vote) is reported, since GPU recovery relies on the collapse.
 */
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/regulator/consumer.h>

#define GDSC_SW_COLLAPSE	BIT(0)
#define GDSC_HW_CONTROL		BIT(1)
#define GDSC_PWR_ON		BIT(31)
#define GMEM_CLAMP_IO		BIT(0)

struct regpd {
	struct generic_pm_domain pd;
	struct device *dev;
	struct regulator *reg;
	struct regulator *level;	/* optional rail level held while the domain is on (xpeng,level-on) */
	u32 level_on;
	void __iomem *gdscr, *domain;
	bool force_off_only;
	bool hold_on_idle;	/* xpeng,hold-on-idle: idle power-off keeps the GDSC on (only synced power-off collapses) */
	bool held;		/* the GDSC regulator is still enabled from before an idle power-off */
};

#define to_regpd(d) container_of(d, struct regpd, pd)

static int hold_on_idle = -1;
module_param(hold_on_idle, int, 0644);
MODULE_PARM_DESC(hold_on_idle, "override xpeng,hold-on-idle: -1 = DT, 0 = always collapse, 1 = hold (A/B testing)");

static bool trace;
module_param(trace, bool, 0644);
MODULE_PARM_DESC(trace, "log every power transition with the GDSC register (bring-up)");

static int regpd_on(struct generic_pm_domain *domain)
{
	struct regpd *r = to_regpd(domain);
	int ret;

	/*
	 * The GDSC's parent supply carries no level: powering the domain up with the rail at retention after an
	 * idle period (the SMMU raises its bus vote only after genpd powered the domain) left the GPU SMMU with
	 * reset registers or a dead register port (2026-11-15, logs/gpu8xx/crash15-18). Hold a working level
	 * before the GDSC comes up, as the downstream order (SMMU bus vote, then regulator) guaranteed.
	 */
	if (r->level && !r->force_off_only) {
		ret = regulator_set_voltage(r->level, r->level_on, INT_MAX);
		if (!ret)
			ret = regulator_enable(r->level);
		if (ret) {
			dev_err(r->dev, "rail level %u: %d\n", r->level_on, ret);
			return ret;
		}
	}
	if (r->held) {
		/* still on from the last idle power-off: the GDSC never collapsed */
		r->held = false;
		ret = 0;
	} else {
		ret = r->force_off_only ? 0 : regulator_enable(r->reg);
	}
	if (ret && r->level && !r->force_off_only)
		regulator_disable(r->level);

	if (trace)
		dev_info(r->dev, "on: ret %d gdscr %08x\n", ret, r->gdscr ? readl(r->gdscr) : 0);
	return ret;
}

static int regpd_gdsc_collapse(struct regpd *r)
{
	u32 val = readl(r->gdscr);
	int ret;

	if (val & GDSC_HW_CONTROL) {
		dev_warn(r->dev, "GDSC under HW control (0x%08x), not collapsed\n", val);
		return 0;
	}
	if (!(val & GDSC_PWR_ON))
		return 0;					/* the GMU already turned it off */
	udelay(1);						/* staggered memory power-down */
	writel(val | GDSC_SW_COLLAPSE, r->gdscr);
	mb();
	udelay(1);						/* 8 XO cycles before polling */
	ret = readl_poll_timeout_atomic(r->gdscr, val, !(val & GDSC_PWR_ON), 1, 1500);
	if (ret) {
		dev_err(r->dev, "GDSC did not collapse (0x%08x)\n", val);
		return ret;
	}
	if (r->domain) {
		writel(readl(r->domain) | GMEM_CLAMP_IO, r->domain);
		mb();
	}
	dev_info(r->dev, "forced off (GDSCR was on)\n");
	return 0;
}

static int regpd_off(struct generic_pm_domain *domain)
{
	struct regpd *r = to_regpd(domain);
	int ret;

	if (r->force_off_only) {
		u32 before = r->gdscr ? readl(r->gdscr) : 0;
		ret = r->gdscr ? regpd_gdsc_collapse(r) : 0;
		if (trace)
			dev_info(r->dev, "off: ret %d gdscr %08x -> %08x domain %08x\n", ret, before,
				 r->gdscr ? readl(r->gdscr) : 0, r->domain ? readl(r->domain) : 0);
		return ret;
	}

	/*
	 * GPU CX on lahaina: a CX GDSC collapse that lasts an idle period (seconds) intermittently came back with
	 * the GPU SMMU's state lost or corrupted (reset ID registers, dead register port, broken translations;
	 * logs/gpu8xx/crash9-21, 2026-11-15), which ends in a SoC reset. Short collapses (recovery: synced
	 * power-off, then power-on within ms) never failed, and holding CX on fixed it (60/60). Until the real
	 * cause is found, an idle power-off keeps the GDSC on; clocks still gate and the rail level vote drops.
	 */
	if ((hold_on_idle < 0 ? r->hold_on_idle : hold_on_idle) && !domain->synced_poweroff) {
		r->held = true;
		if (r->level) {
			regulator_disable(r->level);
			regulator_set_voltage(r->level, 0, INT_MAX);
		}
		if (trace)
			dev_info(r->dev, "off: held on (idle), gdscr %08x\n", r->gdscr ? readl(r->gdscr) : 0);
		return 0;
	}

	ret = regulator_disable(r->reg);
	if (!ret && r->level) {
		regulator_disable(r->level);
		regulator_set_voltage(r->level, 0, INT_MAX);
	}
	/*
	 * A synced power-off (drm/msm recovery: dev_pm_genpd_synced_poweroff + wait for GENPD_NOTIFY_OFF) relies on
	 * the GDSC really collapsing, that is what resets the GPU core. Report "off" only once it has.
	 */
	if (!ret && domain->synced_poweroff && r->gdscr) {
		u32 val;
		int t = readl_poll_timeout(r->gdscr, val, !(val & GDSC_PWR_ON), 100, 500000);
		dev_info(r->dev, "synced power-off: %s (gdscr %08x)\n", t ? "GDSC STILL ON after 500 ms" : "collapsed", val);
	}
	if (trace && r->gdscr) {
		udelay(50);
		dev_info(r->dev, "off: ret %d gdscr %08x (%s)\n", ret, readl(r->gdscr),
			 readl(r->gdscr) & GDSC_PWR_ON ? "STILL ON: other votes" : "collapsed");
	}
	return ret;
}

static int regpd_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct regpd *r;
	int ret;

	r = devm_kzalloc(dev, sizeof(*r), GFP_KERNEL);
	if (!r)
		return -ENOMEM;

	r->reg = devm_regulator_get(dev, "pd");
	if (IS_ERR(r->reg))
		return dev_err_probe(dev, PTR_ERR(r->reg), "no pd-supply\n");

	r->level = devm_regulator_get_optional(dev, "level");
	if (IS_ERR(r->level)) {
		if (PTR_ERR(r->level) == -EPROBE_DEFER)
			return -EPROBE_DEFER;
		r->level = NULL;
	} else if (of_property_read_u32(dev->of_node, "xpeng,level-on", &r->level_on)) {
		dev_warn(dev, "level-supply without xpeng,level-on: ignored\n");
		r->level = NULL;
	}

	r->dev = dev;
	r->force_off_only = of_property_read_bool(dev->of_node, "xpeng,force-off-only");
	r->hold_on_idle = of_property_read_bool(dev->of_node, "xpeng,hold-on-idle");
	/* the registers belong to the gdsc regulator driver as well: map without claiming them */
	{
		int i = of_property_match_string(dev->of_node, "reg-names", "gdscr");
		struct resource res;
		if (i >= 0 && !of_address_to_resource(dev->of_node, i, &res))
			r->gdscr = devm_ioremap(dev, res.start, resource_size(&res));
		i = of_property_match_string(dev->of_node, "reg-names", "domain");
		if (i >= 0 && !of_address_to_resource(dev->of_node, i, &res))
			r->domain = devm_ioremap(dev, res.start, resource_size(&res));
	}
	if (r->force_off_only && !r->gdscr)
		dev_warn(dev, "force-off-only without a gdscr register: power-off cannot collapse the GDSC\n");
	r->pd.name = dev_name(dev);
	r->pd.power_on = regpd_on;
	r->pd.power_off = regpd_off;

	ret = pm_genpd_init(&r->pd, NULL, true);
	if (ret)
		return ret;

	ret = of_genpd_add_provider_simple(dev->of_node, &r->pd);
	if (ret) {
		pm_genpd_remove(&r->pd);
		return ret;
	}
	dev_info(dev, "power domain on %s%s%s, rail level %u\n", "pd-supply", r->force_off_only ? " (force-off only)" : "",
		 r->hold_on_idle ? " (held on when idle)" : "", r->level ? r->level_on : 0);
	return 0;
}

static const struct of_device_id regpd_match[] = {
	{ .compatible = "xpeng,regulator-pd" },
	{ }
};
MODULE_DEVICE_TABLE(of, regpd_match);

static struct platform_driver regpd_driver = {
	.probe = regpd_probe,
	.driver = { .name = "xpeng_regpd", .of_match_table = regpd_match, .suppress_bind_attrs = true },
};
module_platform_driver(regpd_driver);

MODULE_DESCRIPTION("xpeng: regulator-backed power domain (GPU GDSCs for drm/msm)");
MODULE_LICENSE("GPL");
