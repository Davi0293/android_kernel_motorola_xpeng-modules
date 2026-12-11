# xpeng ROM build step 21-camera: camera: the 5.4-era camera techpack (CamX UAPI), Moto cci_intf, wl2866d LDO (build-camera.sh)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/techpack/camera,CAMERA_ROOT=$(call xs,xpeng/techpack/camera) KCFLAGS="$(XKCFLAGS) -DCONFIG_CAMERA_VOLTAGE_COMPATIBLE=1 -DCONFIG_CAMERA_DISABLE_VSYNC_IRQ=1 -DCONFIG_MSM_GLOBAL_SYNX_MODULE=1 -I$(call xs,xpeng/techpack/synx) -I$(call xs,xpeng/techpack/k5inc) -include $(call xs,xpeng/techpack/camera)/include/xpeng_cam_compat.h $(XLEGACY_CFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,xpeng/techpack/synx)")
	+$(call xbuild,motorola/drivers/media/cci_intf,CAMERA_ROOT=$(call xs,xpeng/techpack/camera) KCFLAGS="$(XKCFLAGS) -DCONFIG_CAMERA_VOLTAGE_COMPATIBLE=1 -DCONFIG_CAMERA_DISABLE_VSYNC_IRQ=1 -DCONFIG_MSM_GLOBAL_SYNX_MODULE=1 -I$(call xs,xpeng/techpack/synx) -I$(call xs,xpeng/techpack/k5inc) -include $(call xs,xpeng/techpack/camera)/include/xpeng_cam_compat.h $(XLEGACY_CFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,xpeng/techpack/camera) $(call xsym,xpeng/techpack/synx)")
	+$(call xbuild,motorola/drivers/regulator/wl2866d,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,xpeng/techpack/camera)
	+$(call xinstall,motorola/drivers/media/cci_intf)
	+$(call xinstall,motorola/drivers/regulator/wl2866d)
