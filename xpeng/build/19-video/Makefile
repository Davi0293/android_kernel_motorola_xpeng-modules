# xpeng ROM build step 19-video: video: the 5.4 msm_vidc (HFI gen1) the vendor codec2 HAL needs (build-video.sh)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/techpack/video,KCFLAGS="$(XKCFLAGS) -include $(call xs,xpeng/techpack/video)/include/xpeng_vidc_compat.h $(XLEGACY_CFLAGS)")

modules_install:
	+$(call xinstall,xpeng/techpack/video)
