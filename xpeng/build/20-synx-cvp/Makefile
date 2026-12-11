# xpeng ROM build step 20-synx-cvp: synx v1 (synx-driver, qcom_ipc_lite) + msm-cvp from the 5.10 kernel (build-cvp.sh)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/techpack/synx,CONFIG_MSM_GLOBAL_SYNX=m KCFLAGS="$(XKCFLAGS) -DCONFIG_MSM_GLOBAL_SYNX_MODULE=1 -DCONFIG_MSM_CVP_MODULE=1 -I$(call xs,xpeng/techpack/k5inc) -I$(call xs,xpeng/techpack/synx) $(XLEGACY_CFLAGS)")
	+$(call xbuild,xpeng/techpack/cvp,CONFIG_MSM_CVP=m KCFLAGS="$(XKCFLAGS) -DCONFIG_MSM_GLOBAL_SYNX_MODULE=1 -DCONFIG_MSM_CVP_MODULE=1 -I$(call xs,xpeng/techpack/k5inc) -I$(call xs,xpeng/techpack/synx) $(XLEGACY_CFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,xpeng/techpack/synx)")

modules_install:
	+$(call xinstall,xpeng/techpack/synx)
	+$(call xinstall,xpeng/techpack/cvp)
