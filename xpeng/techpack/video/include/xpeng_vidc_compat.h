/* SPDX-License-Identifier: GPL-2.0-only */
/* xpeng 6.6: compat for the 5.4 msm_vidc (tools/k66/build-video.sh, -include'd into every file). */
#ifndef XPENG_VIDC_COMPAT_H
#define XPENG_VIDC_COMPAT_H
#include <linux/videodev2.h>
#include <linux/qcom-dma-mapping.h>	/* DMA_ATTR_DELAYED_UNMAP */
/* 5.11 renamed the MPEG control class to CODEC for the kernel; same values (0x00990000), the HAL ABI is unchanged */
#ifndef V4L2_CTRL_CLASS_MPEG
#define V4L2_CTRL_CLASS_MPEG	V4L2_CTRL_CLASS_CODEC
#endif
#ifndef V4L2_CID_MPEG_CLASS
#define V4L2_CID_MPEG_CLASS	V4L2_CID_CODEC_CLASS
#endif
#ifndef V4L2_CID_MPEG_BASE
#define V4L2_CID_MPEG_BASE	V4L2_CID_CODEC_BASE
#endif
/* 5.4/5.10 QCOM LLCC IOMMU hint: gone in 6.6 (the 6.6 video-driver also passes 0) */
#ifndef DMA_ATTR_IOMMU_USE_UPSTREAM_HINT
#define DMA_ATTR_IOMMU_USE_UPSTREAM_HINT	0UL
#endif

/* 5.x QCOM of_fdt_get_ddrtype(): /memory ddr_device_type (xpeng: 8 = LPDDR5), -ENOENT when absent */
#include <linux/of.h>
static inline int xpeng_of_fdt_get_ddrtype(void)
{
	struct device_node *np = of_find_node_by_path("/memory");
	u32 t;
	int rc;

	if (!np)
		return -ENOENT;
	rc = of_property_read_u32(np, "ddr_device_type", &t);
	of_node_put(np);
	return rc ? -ENOENT : (int)t;
}
#define of_fdt_get_ddrtype xpeng_of_fdt_get_ddrtype
#endif
