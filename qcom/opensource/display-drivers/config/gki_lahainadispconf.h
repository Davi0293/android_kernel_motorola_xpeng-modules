/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2020, The Linux Foundation. All rights reserved.
 */

#define CONFIG_DRM_MSM 1
#define CONFIG_DRM_MSM_SDE 1
#define CONFIG_SYNC_FILE 1
#define CONFIG_DRM_MSM_DSI 1
#define CONFIG_DSI_PARSER 1
#define CONFIG_DRM_SDE_WB 1
#define CONFIG_DRM_MSM_REGISTER_LOGGING 1
#define CONFIG_DRM_SDE_EVTLOG_DEBUG 1
#define CONFIG_QCOM_MDSS_PLL 1
#define CONFIG_GKI_DISPLAY 1
#define CONFIG_DRM_SDE_RSC 1

/* xpeng 6.6: DRR on, no HDCP (the headers use their stubs). M12: DP + MST back on, DP audio
 * through the mm-drivers msm_ext_display module (dp_audio.c tests IS_ENABLED) */
#define CONFIG_DRM_MSM_DP 1
#define CONFIG_DRM_MSM_DP_MST 1
#define CONFIG_MSM_EXT_DISPLAY 1
#define CONFIG_DRM_DYNAMIC_REFRESH_RATE 1
#undef CONFIG_HDCP_QSEECOM
#undef CONFIG_HDCP_QSEECOM_MODULE
