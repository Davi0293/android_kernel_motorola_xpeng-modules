# xpeng ROM build step 01-utags: utags (Moto partition tags, /proc/config, /proc/hw)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,motorola/drivers/misc/utags,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,motorola/drivers/misc/utags)
