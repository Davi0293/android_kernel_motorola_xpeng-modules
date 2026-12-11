# xpeng ROM build step 22-fingerprint: fingerprint: Egis rbs_fps_mmi, FPC fpc1020_mmi, Goodix goodix_fod_mmi (init.oem.fingerprint2.sh keeps the one present)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,motorola/drivers/input/misc/rbs_fps_mmi,KCFLAGS="$(XKCFLAGS)")
	+$(call xbuild,motorola/drivers/input/misc/fpc_fps_mmi,CONFIG_INPUT_MISC_FPC1020_SAVE_TO_CLASS_DEVICE=y KCFLAGS="$(XKCFLAGS)")
	+$(call xbuild,motorola/drivers/input/misc/goodix_fod_mmi,KCFLAGS="$(XKCFLAGS)" KBUILD_EXTRA_SYMBOLS=)

modules_install:
	+$(call xinstall,motorola/drivers/input/misc/rbs_fps_mmi)
	+$(call xinstall,motorola/drivers/input/misc/fpc_fps_mmi)
	+$(call xinstall,motorola/drivers/input/misc/goodix_fod_mmi)
