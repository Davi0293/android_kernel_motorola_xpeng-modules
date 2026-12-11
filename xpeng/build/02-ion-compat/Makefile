# xpeng ROM build step 02-ion-compat: ion_compat: /dev/ion for the 5.4-era vendor on dma-buf heaps
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/drivers/ion_compat,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,xpeng/drivers/ion_compat)
