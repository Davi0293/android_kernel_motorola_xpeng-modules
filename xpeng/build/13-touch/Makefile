# xpeng ROM build step 13-touch: touch: Moto stack (sensors_class mmi_relay mmi_annotate mmi_info touchscreen_mmi nova_0flash_mmi), build-touch.sh
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,motorola/drivers/sensors,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include)")
	+$(call xbuild,motorola/drivers/mmi_relay,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include)")
	+$(call xbuild,motorola/drivers/mmi_annotate,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include)")
	+$(call xbuild,motorola/drivers/mmi_info,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include)" KBUILD_EXTRA_SYMBOLS="$(call xsym,motorola/drivers/mmi_annotate)")
	+$(call xbuild,motorola/drivers/input/touchscreen/touchscreen_mmi,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include)" CONFIG_DRM_PANEL_EVENT_NOTIFICATIONS=y CONFIG_BOARD_USES_DOUBLE_TAP_CTRL=y KBUILD_EXTRA_SYMBOLS="$(call xsym,motorola/drivers/sensors) $(call xsym,motorola/drivers/mmi_relay)")
	+$(call xbuild,motorola/drivers/input/touchscreen/nova_0flash_mmi,KCFLAGS="$(XKCFLAGS) -I$(call xs,motorola/include)" CONFIG_DRM_PANEL_EVENT_NOTIFICATIONS=y CONFIG_BOARD_USES_DOUBLE_TAP_CTRL=y CONFIG_INPUT_TOUCHSCREEN_MMI_NVT=y CONFIG_INPUT_NOVA_0FLASH_MMI_NOTIFY_TOUCH_STATE=y CONFIG_NOVA_ESD_ENABLE=y KBUILD_EXTRA_SYMBOLS="$(call xsym,motorola/drivers/input/touchscreen/touchscreen_mmi) $(call xsym,motorola/drivers/mmi_info) $(call xsym,qcom/opensource/display-drivers/msm)")

modules_install:
	+$(call xinstall,motorola/drivers/sensors)
	+$(call xinstall,motorola/drivers/mmi_relay)
	+$(call xinstall,motorola/drivers/mmi_annotate)
	+$(call xinstall,motorola/drivers/mmi_info)
	+$(call xinstall,motorola/drivers/input/touchscreen/touchscreen_mmi)
	+$(call xinstall,motorola/drivers/input/touchscreen/nova_0flash_mmi)
