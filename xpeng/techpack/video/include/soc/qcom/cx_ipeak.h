/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * xpeng 5.10: no CX iPeak driver (CX rail peak-current mitigation) on this
 * kernel; the !CONFIG_QCOM_CX_IPEAK inline stubs of the 5.4 header.
 */
#ifndef __SOC_COM_CX_IPEAK_H
#define __SOC_COM_CX_IPEAK_H

struct device_node;
struct cx_ipeak_client;

static inline struct cx_ipeak_client *cx_ipeak_register(
		struct device_node *dev_node, const char *client_name)
{
	return NULL;
}

static inline void cx_ipeak_unregister(struct cx_ipeak_client *client)
{
}

static inline int cx_ipeak_update(struct cx_ipeak_client *ipeak_client,
			bool vote)
{
	return 0;
}

static inline int cx_ipeak_victim_register(struct cx_ipeak_client *client,
		int (*victim_cb)(void *, u32, bool), void *data)
{
	return 0;
}

static inline void cx_ipeak_victim_unregister(struct cx_ipeak_client *client)
{
}
#endif
