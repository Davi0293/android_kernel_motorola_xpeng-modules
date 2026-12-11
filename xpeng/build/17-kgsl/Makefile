# xpeng ROM build step 17-kgsl: GPU: kgsl (graphics-kernel, A660 on lahaina)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,qcom/opensource/graphics-kernel,KGSL_PATH=$(call xs,qcom/opensource/graphics-kernel) KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,qcom/opensource/graphics-kernel)
