# xpeng ROM build step 12-backlight: leds_aw99703 (display backlight)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,motorola/drivers/leds/leds_aw99703,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,motorola/drivers/leds/leds_aw99703)
