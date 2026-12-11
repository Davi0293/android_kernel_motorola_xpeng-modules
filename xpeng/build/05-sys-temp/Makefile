# xpeng ROM build step 05-sys-temp: mmi_sys_temp: Moto front_temp/back_temp thermal zones
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,motorola/drivers/misc/mmi_sys_temp,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,motorola/drivers/misc/mmi_sys_temp)
