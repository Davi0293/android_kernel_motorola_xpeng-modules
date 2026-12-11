# xpeng ROM build step 23-pstore: xpeng_warm_reset (PMIC warm reset on panic) + xpeng_ramoops (pstore that survives it)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/drivers/xpeng_warm_reset,KCFLAGS="$(XKCFLAGS)")
	+$(call xbuild,xpeng/drivers/xpeng_ramoops,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,xpeng/drivers/xpeng_warm_reset)
	+$(call xinstall,xpeng/drivers/xpeng_ramoops)
