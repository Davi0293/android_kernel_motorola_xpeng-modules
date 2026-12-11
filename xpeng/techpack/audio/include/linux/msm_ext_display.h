/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * xpeng 6.6: msm_ext_display.h lives in M6 mm-drivers/msm_ext_display/include (build-audio.sh adds the -I).
 * Its real prototypes are behind IS_ENABLED(CONFIG_MSM_EXT_DISPLAY), which the K6 .config does not carry
 * (msm_ext_display.ko is built out of tree): without this the DP audio codec would link to 0-returning stubs.
 */
#ifndef __XPENG_LINUX_MSM_EXT_DISPLAY_H
#define __XPENG_LINUX_MSM_EXT_DISPLAY_H
#ifndef CONFIG_MSM_EXT_DISPLAY_MODULE
#define CONFIG_MSM_EXT_DISPLAY_MODULE 1
#endif
#include <msm_ext_display.h>
#endif
