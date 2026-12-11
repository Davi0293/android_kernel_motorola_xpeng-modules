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

#endif
