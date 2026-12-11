/* SPDX-License-Identifier: GPL-2.0 */
/* xpeng 5.10: no msm_pm; same value as the 5.4 !CONFIG_MSM_PM stub */
#ifndef __XPENG_SOC_QCOM_PM_H
#define __XPENG_SOC_QCOM_PM_H
#include <linux/types.h>
static inline s32 msm_cpuidle_get_deep_idle_latency(void) { return 0; }
#endif
