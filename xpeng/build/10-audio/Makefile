# xpeng ROM build step 10-audio: audio: the 5.4-era audio techpack (Elite ADSP) + aw88261 amps (build-audio.sh)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/techpack/audio,MODNAME=audio_dlkm AUDIO_ROOT=$(call xs,xpeng/techpack/audio) CONFIG_SND_PRI_MI2S_AW882XX=y CONFIG_AUDIO_QGKI=y CONFIG_AW882XX_DRIVER_V1=y KCFLAGS="$(XKCFLAGS) -I$(KERNEL_SRC)/drivers/base -I$(KERNEL_SRC)/drivers/pinctrl -I$(call xs,xpeng/techpack/audio)/include/uapi -I$(call xs,xpeng/techpack/audio)/include/uapi/audio -I$(call xs,xpeng/techpack/audio)/include -include $(call xs,xpeng/techpack/audio)/include/xpeng_audio_compat.h -DCONFIG_AUDIO_QGKI=1 -I$(call xs,qcom/opensource/mm-drivers/msm_ext_display/include) -Wno-tautological-pointer-compare -Wno-tautological-overlap-compare -Wno-unused-variable -Wno-unused-function -Wno-unused-but-set-variable -Wno-missing-prototypes -Wno-missing-declarations -Wno-strict-prototypes -ferror-limit=0 -Wno-error=format -Werror=format-insufficient-args -Werror=format-extra-args -Wno-error=array-bounds -Wno-error=implicit-fallthrough -fstrict-flex-arrays=0" KBUILD_EXTRA_SYMBOLS="$(call xsym,qcom/opensource/mm-drivers/msm_ext_display)")

modules_install:
	+$(call xinstall,xpeng/techpack/audio)
