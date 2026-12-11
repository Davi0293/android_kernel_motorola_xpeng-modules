# xpeng ROM build step 09-ext-display: msm_ext_display (DP audio; display and audio link against it)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,qcom/opensource/mm-drivers/msm_ext_display,MSM_EXT_DISPLAY_ROOT=$(call xs,qcom/opensource/mm-drivers) KCFLAGS="$(XKCFLAGS) -I$(call xs,qcom/opensource/mm-drivers/msm_ext_display/include)")

modules_install:
	+$(call xinstall,qcom/opensource/mm-drivers/msm_ext_display)
