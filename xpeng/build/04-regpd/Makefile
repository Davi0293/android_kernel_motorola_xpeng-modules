# xpeng ROM build step 04-regpd: xpeng_regpd: GPU GDSC regulators as power domains (in-tree drm/msm GPU stack, shipped unused with kgsl)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/drivers/xpeng_regpd,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,xpeng/drivers/xpeng_regpd)
