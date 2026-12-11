/* SPDX-License-Identifier: GPL-2.0 */
/*
 * xpeng 5.10: compat shims for building the lahaina 5.4 (APR/Elite) audio
 * techpack against 5.10. Force-included by tools/build-audio.sh.
 */
#ifndef __XPENG_AUDIO_COMPAT_H
#define __XPENG_AUDIO_COMPAT_H

#include <linux/version.h>
#include <sound/soc.h>

/* 5.9 renamed snd_soc_component_read32() back to snd_soc_component_read() */
static inline unsigned int snd_soc_component_read32(
		struct snd_soc_component *component, unsigned int reg)
{
	return snd_soc_component_read(component, reg);
}


/* 5.10: kzfree() -> kfree_sensitive() */
#include <linux/slab.h>
#define kzfree(p) kfree_sensitive(p)

/* 5.7 replaced the PM_QOS_CPU_DMA_LATENCY class with cpu_latency_qos */
#include <linux/pm_qos.h>
#define PM_QOS_CPU_DMA_LATENCY			1
#define PM_QOS_CPU_DMA_LAT_DEFAULT_VALUE	PM_QOS_CPU_LATENCY_DEFAULT_VALUE
#define pm_qos_add_request(req, cls, val)	cpu_latency_qos_add_request(req, val)
#define pm_qos_update_request(req, val)		cpu_latency_qos_update_request(req, val)
#define pm_qos_remove_request(req)		cpu_latency_qos_remove_request(req)
#define pm_qos_request_active(req)		cpu_latency_qos_request_active(req)

/* y2038: struct timeval/timespec left the kernel API (q6asm latency stats) */
#include <linux/ktime.h>
struct timeval {
	long tv_sec;
	long tv_usec;
};
struct timespec {
	long tv_sec;
	long tv_nsec;
};
static inline struct timespec ktime_to_timespec(ktime_t kt)
{
	struct timespec64 t = ktime_to_timespec64(kt);
	struct timespec r = { .tv_sec = t.tv_sec, .tv_nsec = t.tv_nsec };

	return r;
}

#include <linux/compat.h>

/* 5.10 snd_soc_get_pcm_runtime() takes the dai_link; 5.4 took its name */
static inline struct snd_soc_pcm_runtime *xpeng_get_pcm_runtime(
		struct snd_soc_card *card, const char *dai_link_name)
{
	struct snd_soc_pcm_runtime *rtd;

	for_each_card_rtds(card, rtd)
		if (rtd->dai_link->name && !strcmp(rtd->dai_link->name, dai_link_name))
			return rtd;
	return NULL;
}

/* pcm_local.h is private to sound/core */
#ifndef PCM_RUNTIME_CHECK
#define PCM_RUNTIME_CHECK(sub) snd_BUG_ON(!(sub) || !(sub)->runtime)
#endif

/*
 * xpeng 6.6: ACK 5.10 multi-value mixer control (4233dfd7c097), absent in 6.6.
 * Kept module-local on purpose (not in vmlinux, research §3). The info handler
 * is static inline: every user file gets its own copy, no export needed.
 */
#include <linux/string.h>
struct soc_multi_mixer_control {
	int min, max, platform_max, count;
	unsigned int reg, rreg, shift, rshift, invert;
};

static inline int snd_soc_info_multi_ext(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_info *uinfo)
{
	struct soc_multi_mixer_control *mc =
		(struct soc_multi_mixer_control *)kcontrol->private_value;
	int platform_max;

	if (!mc->platform_max)
		mc->platform_max = mc->max;
	platform_max = mc->platform_max;

	if (platform_max == 1 && !strnstr(kcontrol->id.name, " Volume", 30))
		uinfo->type = SNDRV_CTL_ELEM_TYPE_BOOLEAN;
	else
		uinfo->type = SNDRV_CTL_ELEM_TYPE_INTEGER;

	uinfo->count = mc->count;
	uinfo->value.integer.min = 0;
	uinfo->value.integer.max = platform_max;
	return 0;
}

#define SOC_SINGLE_MULTI_EXT(xname, xreg, xshift, xmax, xinvert, xcount,\
	xhandler_get, xhandler_put) \
{	.iface = SNDRV_CTL_ELEM_IFACE_MIXER, .name = xname, \
	.info = snd_soc_info_multi_ext, \
	.get = xhandler_get, .put = xhandler_put, \
	.private_value = (unsigned long)&(struct soc_multi_mixer_control) \
		{.reg = xreg, .shift = xshift, .rshift = xshift, .max = xmax, \
		.count = xcount, .platform_max = xmax, .invert = xinvert} }

/* 6.6: soc_pcm_runtime lost num_codecs/num_cpus (dai_link carries them) */
#define xpeng_rtd_num_codecs(rtd)	((rtd)->dai_link->num_codecs)
#define xpeng_rtd_num_cpus(rtd)		((rtd)->dai_link->num_cpus)

/* 6.6 firmware loader renamed FW_ACTION_HOTPLUG */
#include <linux/firmware.h>
#ifndef FW_ACTION_HOTPLUG
#define FW_ACTION_HOTPLUG FW_ACTION_UEVENT
#endif

/*
 * 6.6: .copy_user(void __user *) became .copy(struct iov_iter *). The PCM core
 * builds a fresh single-segment iter per transfer (pcm_lib.c do_transfer:
 * import_ubuf or kvec), so the 5.4 user-pointer handler can be reused.
 */
#include <linux/uio.h>
#define XPENG_COMPONENT_COPY_ITER(newfn, oldfn) \
static int newfn(struct snd_soc_component *c, struct snd_pcm_substream *s, \
		 int ch, unsigned long pos, struct iov_iter *it, \
		 unsigned long bytes) \
{ \
	if (!user_backed_iter(it)) \
		return -EFAULT; \
	return oldfn(c, s, ch, pos, (void __user *)iter_iov_addr(it), bytes); \
}

/*
 * 6.6: msm hyp_assign_phys() is gone; upstream qcom_scm_assign_mem() takes a
 * source-VM bitmask and a {vmid, perm} array (AK6 msm_audio_ion.c pattern).
 */
#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/bits.h>
static inline int hyp_assign_phys(phys_addr_t addr, u64 size, int *src_vm,
				  int src_n, int *dst_vm, int *dst_perm,
				  int dst_n)
{
	struct qcom_scm_vmperm vp[4];
	u64 src = 0;
	int i;

	if (dst_n < 1 || dst_n > ARRAY_SIZE(vp))
		return -EINVAL;
	for (i = 0; i < src_n; i++)
		src |= BIT_ULL(src_vm[i]);
	for (i = 0; i < dst_n; i++) {
		vp[i].vmid = dst_vm[i];
		vp[i].perm = dst_perm[i];
	}
	return qcom_scm_assign_mem(addr, size, &src, vp, dst_n);
}

#endif
