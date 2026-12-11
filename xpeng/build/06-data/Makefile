# xpeng ROM build step 06-data: modem data path: rmnet_mem, dataipa (gsim ipam ipanetm), rmnet_core/ctl, rmnet_offload/shs (build-data.sh)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,qcom/opensource/datarmnet-ext/mem,KCFLAGS="$(XKCFLAGS)")
	+$(call xbuild,qcom/opensource/dataipa,DATAIPADRVTOP=$(call xs,qcom/opensource/dataipa/drivers/platform/msm) KCFLAGS="$(XKCFLAGS) -I$(call xs,qcom/opensource/datarmnet-ext/mem)" KBUILD_EXTRA_SYMBOLS="$(call xsym,qcom/opensource/datarmnet-ext/mem)")
	+$(call xbuild,qcom/opensource/datarmnet/core,KCFLAGS="$(XKCFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,qcom/opensource/dataipa) $(call xsym,qcom/opensource/datarmnet-ext/mem)")
	+$(call xbuild,qcom/opensource/datarmnet-ext/offload,RMNET_CORE_INC_DIR=$(call xs,qcom/opensource/datarmnet/core) KCFLAGS="$(XKCFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,qcom/opensource/dataipa) $(call xsym,qcom/opensource/datarmnet/core) $(call xsym,qcom/opensource/datarmnet-ext/mem)")
	+$(call xbuild,qcom/opensource/datarmnet-ext/shs,RMNET_CORE_INC_DIR=$(call xs,qcom/opensource/datarmnet/core) KCFLAGS="$(XKCFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,qcom/opensource/dataipa) $(call xsym,qcom/opensource/datarmnet/core) $(call xsym,qcom/opensource/datarmnet-ext/mem)")

modules_install:
	+$(call xinstall,qcom/opensource/datarmnet-ext/mem)
	+$(call xinstall,qcom/opensource/dataipa)
	+$(call xinstall,qcom/opensource/datarmnet/core)
	+$(call xinstall,qcom/opensource/datarmnet-ext/offload)
	+$(call xinstall,qcom/opensource/datarmnet-ext/shs)
