# xpeng ROM build step 11-display: display: msm_drm (display-drivers, lahaina config)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,qcom/opensource/display-drivers/msm,DISPLAY_ROOT=$(call xs,qcom/opensource/display-drivers) KCFLAGS="$(XKCFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,qcom/opensource/mm-drivers/msm_ext_display)")

modules_install:
	+$(call xinstall,qcom/opensource/display-drivers/msm)
