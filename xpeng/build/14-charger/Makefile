# xpeng ROM build step 14-charger: charger: Moto stack on QTI battery charger (bm_adsp_ulog mmi_charger qti_glink_charger qpnp_adaptive_charge), build-charger.sh
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,motorola/drivers/power/bm_adsp_ulog,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include) -I$(call xs,motorola/drivers/power/mmi_charger)")
	+$(call xbuild,motorola/drivers/power/mmi_charger,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include) -I$(call xs,motorola/drivers/power/mmi_charger)" TARGET_BUILD_VARIANT=userdebug KBUILD_EXTRA_SYMBOLS="$(call xsym,motorola/drivers/mmi_info)")
	+$(call xbuild,motorola/drivers/power/qti_glink_charger,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include) -I$(call xs,motorola/drivers/power/mmi_charger)" KBUILD_EXTRA_SYMBOLS="$(call xsym,motorola/drivers/power/mmi_charger) $(call xsym,motorola/drivers/power/bm_adsp_ulog)")
	+$(call xbuild,motorola/drivers/power/qpnp_adaptive_charge,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include) -I$(call xs,motorola/drivers/power/mmi_charger)" CONFIG_USE_MMI_CHARGER=y KBUILD_EXTRA_SYMBOLS="$(call xsym,motorola/drivers/power/mmi_charger)")

modules_install:
	+$(call xinstall,motorola/drivers/power/bm_adsp_ulog)
	+$(call xinstall,motorola/drivers/power/mmi_charger)
	+$(call xinstall,motorola/drivers/power/qti_glink_charger)
	+$(call xinstall,motorola/drivers/power/qpnp_adaptive_charge)
