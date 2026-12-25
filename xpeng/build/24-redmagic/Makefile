# xpeng ROM build step 24-redmagic: RedMagic OS 12 hardware & compatibility bridge (zte_misc, xpeng_redmagic)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/drivers/xpeng_redmagic,KCFLAGS="$(XKCFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,motorola/drivers/power/mmi_charger) $(call xsym,motorola/drivers/input/touchscreen/touchscreen_mmi) $(call xsym,motorola/drivers/input/touchscreen/nova_0flash_mmi)")

modules_install:
	+$(call xinstall,xpeng/drivers/xpeng_redmagic)
