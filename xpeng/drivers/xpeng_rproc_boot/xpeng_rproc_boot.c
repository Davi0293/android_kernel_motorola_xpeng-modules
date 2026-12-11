// SPDX-License-Identifier: GPL-2.0-only
/*
 * xpeng_rproc_boot - legacy (msm-5.4 PIL/SSR) userspace shims for lahaina on the 6.6
 * remoteproc stack, so the unmodified LOS xpeng vendor can start the remoteprocs.
 * (6.6 copy of tools/xpeng-rproc-boot: also boot_cdsp and boot_slpi. 6.6 has no sensors_ssc
 * and no SLPI loader at all; the vendor's init.qcom.rc writes all three boot_* files.)
 *
 *  - /sys/kernel/boot_adsp/boot (write 1 boots ADSP). LOS writes it from init.qcom.rc:70,
 *    init.target.rc:142 and init.qcom.recovery.rc:46. The 5.10 audio-kernel adsp-loader
 *    provides the same file, but it needs AudioReach spf_core and does not work with
 *    the Elite ADSP firmware.
 *  - /sys/bus/msm_subsys/devices/subsysN/{name,state,restart_level} plus
 *    /dev/subsys_<name>. The vendor libmdmdetect.so (pm-service, vendor.per_mgr) lists
 *    /sys/bus/msm_subsys/devices/x/name and opens /dev/subsys_<name> to vote a
 *    peripheral up. Here the first open boots the rproc and the last close shuts it down,
 *    like 5.4 subsystem_get()/subsystem_put().
 *
 * DT:
 *	xpeng_rproc_boot {
 *		compatible = "moto,xpeng-rproc-boot";
 *		qcom,adsp-rproc = <&adsp_pas>;		(each of the three is optional)
 *		qcom,cdsp-rproc = <&cdsp_pas>;
 *		qcom,slpi-rproc = <&slpi_pas>;
 *		qcom,subsys-rprocs = <&modem_pas>;
 *		qcom,subsys-names = "modem";
 *	};
 */
#include <linux/fs.h>
#include <linux/kobject.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/remoteproc.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

#define XSUB_MAX 4

struct xsub {
	struct device dev;		/* /sys/bus/msm_subsys/devices/subsysN */
	struct miscdevice misc;		/* /dev/subsys_<name> */
	struct rproc *rproc;
	const char *name;
	char devname[32];
	int users;
	struct mutex lock;
	bool registered, misc_registered;
};

/* /sys/kernel/boot_<dsp>/boot -> rproc_boot() of the DT phandle */
enum { XB_ADSP, XB_CDSP, XB_SLPI, XB_N };
static const struct { const char *kname, *prop; } xb_boot[XB_N] = {
	[XB_ADSP] = { "boot_adsp", "qcom,adsp-rproc" },
	[XB_CDSP] = { "boot_cdsp", "qcom,cdsp-rproc" },
	[XB_SLPI] = { "boot_slpi", "qcom,slpi-rproc" },
};

struct xboot {
	struct rproc *boot[XB_N];
	struct xsub *subs[XSUB_MAX];
	int nsubs;
};

static struct xboot *xboot;
static DEFINE_MUTEX(adsp_lock);		/* xboot, boot_pending, rproc_boot */
static struct kobject *boot_kobj[XB_N];
static bool boot_pending[XB_N];		/* "1" written before xboot_probe() ran */

/* ---- /sys/kernel/boot_{adsp,cdsp,slpi}/boot ------------------------------------- */
static ssize_t boot_store(struct kobject *kobj, struct kobj_attribute *attr,
			  const char *buf, size_t count)
{
	int val, i, ret = 0;

	if (kstrtoint(buf, 0, &val))
		return -EINVAL;
	if (val != 1)
		return count;
	for (i = 0; i < XB_N && boot_kobj[i] != kobj; i++)
		;
	if (i == XB_N)
		return -ENODEV;

	mutex_lock(&adsp_lock);
	if (!xboot || !xboot->boot[i])
		boot_pending[i] = true;		/* xboot_probe() boots it */
	else if (xboot->boot[i]->state != RPROC_RUNNING)
		ret = rproc_boot(xboot->boot[i]);
	mutex_unlock(&adsp_lock);
	if (ret)
		pr_err("xpeng_rproc_boot: %s failed: %d\n", xb_boot[i].kname, ret);

	return ret ? ret : count;
}
static struct kobj_attribute boot_attr = __ATTR(boot, 0220, NULL, boot_store);

/* ---- msm_subsys bus --------------------------------------------------------------- */
static struct bus_type msm_subsys_bus = {
	.name = "msm_subsys",
};

static ssize_t name_show(struct device *d, struct device_attribute *a, char *buf)
{
	return sysfs_emit(buf, "%s\n", container_of(d, struct xsub, dev)->name);
}
static DEVICE_ATTR_RO(name);

static ssize_t state_show(struct device *d, struct device_attribute *a, char *buf)
{
	struct xsub *s = container_of(d, struct xsub, dev);

	return sysfs_emit(buf, "%s\n",
			  s->rproc->state == RPROC_RUNNING ? "ONLINE" : "OFFLINE");
}
static DEVICE_ATTR_RO(state);

/*
 * 5.4 restart level <-> 5.10 rproc recovery flag. init.qcom.rc:79-84 (early-boot)
 * writes RELATED: restart only this subsystem when it crashes. SYSTEM = no recovery,
 * which on QTI 5.10 panics the phone (qcom_q6v5_crash_handler_work()).
 */
static ssize_t restart_level_show(struct device *d, struct device_attribute *a, char *buf)
{
	struct xsub *s = container_of(d, struct xsub, dev);

	return sysfs_emit(buf, "%s\n", s->rproc->recovery_disabled ? "SYSTEM" : "RELATED");
}
static ssize_t restart_level_store(struct device *d, struct device_attribute *a,
				   const char *buf, size_t count)
{
	struct xsub *s = container_of(d, struct xsub, dev);

	if (sysfs_streq(buf, "RELATED"))
		s->rproc->recovery_disabled = false;
	else if (sysfs_streq(buf, "SYSTEM"))
		s->rproc->recovery_disabled = true;
	else
		return -EINVAL;
	pr_info("xpeng_rproc_boot: %s restart level %s\n", s->name,
		s->rproc->recovery_disabled ? "SYSTEM" : "RELATED");
	return count;
}
static DEVICE_ATTR_RW(restart_level);

static struct attribute *xsub_attrs[] = {
	&dev_attr_name.attr,
	&dev_attr_state.attr,
	&dev_attr_restart_level.attr,
	NULL,
};
ATTRIBUTE_GROUPS(xsub);

static int xsub_open(struct inode *inode, struct file *file)
{
	/* misc_open() stored the miscdevice in private_data */
	struct xsub *s = container_of(file->private_data, struct xsub, misc);
	int ret = 0;

	mutex_lock(&s->lock);
	if (!s->users) {
		if (s->rproc->state != RPROC_RUNNING)
			ret = rproc_boot(s->rproc);
		if (ret)
			pr_err("xpeng_rproc_boot: %s boot failed: %d\n", s->name, ret);
	}
	if (!ret)
		s->users++;
	mutex_unlock(&s->lock);

	return ret;
}

static int xsub_release(struct inode *inode, struct file *file)
{
	struct xsub *s = container_of(file->private_data, struct xsub, misc);

	mutex_lock(&s->lock);
	if (s->users && !--s->users && s->rproc->state == RPROC_RUNNING)
		rproc_shutdown(s->rproc);
	mutex_unlock(&s->lock);

	return 0;
}

static const struct file_operations xsub_fops = {
	.owner = THIS_MODULE,
	.open = xsub_open,
	.release = xsub_release,
	.llseek = noop_llseek,
};

static void xsub_dev_release(struct device *d)
{
	kfree(container_of(d, struct xsub, dev));
}

static struct rproc *get_rproc(struct device_node *np, const char *prop, int idx)
{
	u32 ph;

	if (of_property_read_u32_index(np, prop, idx, &ph))
		return ERR_PTR(-ENOENT);
	return rproc_get_by_phandle(ph) ? : ERR_PTR(-EPROBE_DEFER);
}

static void xboot_teardown(struct xboot *xb)
{
	int i;

	for (i = 0; i < xb->nsubs; i++) {
		struct xsub *s = xb->subs[i];

		if (s->misc_registered)
			misc_deregister(&s->misc);
		rproc_put(s->rproc);
		if (s->registered)
			device_unregister(&s->dev);	/* frees s */
		else
			put_device(&s->dev);
	}
	xb->nsubs = 0;
	for (i = 0; i < XB_N; i++)
		if (xb->boot[i])
			rproc_put(xb->boot[i]);
}

static int xboot_probe(struct platform_device *pdev)
{
	struct device_node *np = pdev->dev.of_node;
	struct xboot *xb;
	struct rproc *rp;
	int i, n, ret;

	xb = devm_kzalloc(&pdev->dev, sizeof(*xb), GFP_KERNEL);
	if (!xb)
		return -ENOMEM;

	for (i = 0; i < XB_N; i++) {
		rp = get_rproc(np, xb_boot[i].prop, 0);
		if (IS_ERR(rp) && PTR_ERR(rp) == -EPROBE_DEFER) {
			while (i--)
				if (xb->boot[i])
					rproc_put(xb->boot[i]);
			return -EPROBE_DEFER;
		}
		if (!IS_ERR(rp))
			xb->boot[i] = rp;
	}

	n = of_property_count_u32_elems(np, "qcom,subsys-rprocs");
	for (i = 0; i > -1 && i < n && i < XSUB_MAX; i++) {
		struct xsub *s;

		rp = get_rproc(np, "qcom,subsys-rprocs", i);
		if (IS_ERR(rp)) {
			ret = PTR_ERR(rp);
			goto err;
		}

		s = kzalloc(sizeof(*s), GFP_KERNEL);
		if (!s) {
			rproc_put(rp);
			ret = -ENOMEM;
			goto err;
		}
		s->rproc = rp;
		mutex_init(&s->lock);
		if (of_property_read_string_index(np, "qcom,subsys-names", i, &s->name))
			s->name = rp->name;

		device_initialize(&s->dev);
		s->dev.bus = &msm_subsys_bus;
		s->dev.groups = xsub_groups;
		s->dev.release = xsub_dev_release;
		xb->subs[xb->nsubs++] = s;

		dev_set_name(&s->dev, "subsys%d", i);
		ret = device_add(&s->dev);
		if (ret)
			goto err;
		s->registered = true;

		snprintf(s->devname, sizeof(s->devname), "subsys_%s", s->name);
		s->misc.minor = MISC_DYNAMIC_MINOR;
		s->misc.name = s->devname;
		s->misc.fops = &xsub_fops;
		ret = misc_register(&s->misc);
		if (ret)
			goto err;
		s->misc_registered = true;
	}

	mutex_lock(&adsp_lock);
	xboot = xb;
	for (i = 0; i < XB_N; i++) {
		if (boot_pending[i] && xb->boot[i] && xb->boot[i]->state != RPROC_RUNNING) {
			ret = rproc_boot(xb->boot[i]);
			if (ret)
				dev_err(&pdev->dev, "pending %s failed: %d\n", xb_boot[i].kname, ret);
		}
		boot_pending[i] = false;
	}
	mutex_unlock(&adsp_lock);
	platform_set_drvdata(pdev, xb);
	dev_info(&pdev->dev, "boot_adsp=%s boot_cdsp=%s boot_slpi=%s, %d legacy subsys node(s)\n",
		 xb->boot[XB_ADSP] ? "yes" : "no", xb->boot[XB_CDSP] ? "yes" : "no",
		 xb->boot[XB_SLPI] ? "yes" : "no", xb->nsubs);
	return 0;

err:
	xboot_teardown(xb);
	return ret;
}

static int xboot_remove(struct platform_device *pdev)
{
	struct xboot *xb = platform_get_drvdata(pdev);

	mutex_lock(&adsp_lock);
	xboot = NULL;
	mutex_unlock(&adsp_lock);
	xboot_teardown(xb);
	return 0;
}

static const struct of_device_id xboot_match[] = {
	{ .compatible = "moto,xpeng-rproc-boot" },
	{}
};
MODULE_DEVICE_TABLE(of, xboot_match);

static struct platform_driver xboot_driver = {
	.probe = xboot_probe,
	.remove = xboot_remove,
	.driver = {
		.name = "xpeng_rproc_boot",
		.of_match_table = xboot_match,
	},
};

static void xboot_put_kobjs(void)
{
	int i;

	for (i = 0; i < XB_N; i++) {
		kobject_put(boot_kobj[i]);
		boot_kobj[i] = NULL;
	}
}

static int __init xboot_init(void)
{
	int i, ret;

	/*
	 * /sys/kernel/boot_adsp at load, not at probe: modules.softdep only orders
	 * the loads, and the probe waits for the remoteprocs (deferred under
	 * fw_devlink). Created at probe, the name went to the techpack
	 * adsp-loader on one boot (EEXIST: no ADSP, no modem), and an init write
	 * before the probe found no file; such a write is now remembered.
	 */
	for (i = 0; i < XB_N; i++) {
		boot_kobj[i] = kobject_create_and_add(xb_boot[i].kname, kernel_kobj);
		if (!boot_kobj[i] || sysfs_create_file(boot_kobj[i], &boot_attr.attr)) {
			pr_err("xpeng_rproc_boot: no /sys/kernel/%s\n", xb_boot[i].kname);
			kobject_put(boot_kobj[i]);
			boot_kobj[i] = NULL;
		}
	}

	ret = bus_register(&msm_subsys_bus);
	if (ret)
		goto err_kobj;
	ret = platform_driver_register(&xboot_driver);
	if (ret)
		goto err_bus;
	return 0;

err_bus:
	bus_unregister(&msm_subsys_bus);
err_kobj:
	xboot_put_kobjs();
	return ret;
}
module_init(xboot_init);

static void __exit xboot_exit(void)
{
	platform_driver_unregister(&xboot_driver);
	bus_unregister(&msm_subsys_bus);
	xboot_put_kobjs();
}
module_exit(xboot_exit);

MODULE_DESCRIPTION("xpeng: legacy boot_adsp / msm_subsys shims over remoteproc");
MODULE_LICENSE("GPL v2");
