# xpeng ROM build step 16-fastrpc: FastRPC: dsp-kernel frpc-adsprpc (upstream ABI)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,qcom/opensource/dsp-kernel,DSP_ROOT=$(call xs,qcom/opensource/dsp-kernel) KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,qcom/opensource/dsp-kernel)
