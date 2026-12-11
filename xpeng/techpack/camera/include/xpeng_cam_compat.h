/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * xpeng 6.6: compat for the 5.4 camera techpack (tools/k66/build-camera.sh, -include'd into every file).
 * No kernel includes here: several files define pr_fmt after this header is seen.
 */
#ifndef XPENG_CAM_COMPAT_H
#define XPENG_CAM_COMPAT_H
/* 5.x QCOM of_fdt_get_ddrtype(): /memory ddr_device_type (xpeng: 8 = LPDDR5); cam_utils/cam_compat.c */
int xpeng_of_fdt_get_ddrtype(void);
#define of_fdt_get_ddrtype xpeng_of_fdt_get_ddrtype
#endif
