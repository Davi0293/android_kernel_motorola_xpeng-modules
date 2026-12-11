# xpeng ROM build step 07-wlan: Wi-Fi: wlan/platform (cnss2 cnss_utils cnss_nl cnss_prealloc wlan_firmware_service cnss_plat_ipc_qmi_svc) + qcacld-3.0 wlan.ko, profile lahaina_gki_qca6490 (build-wlan.sh)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk
# qcacld-3.0 takes another path when ANDROID_BUILD_TOP is set (build-wlan.sh unsets it)
unexport ANDROID_BUILD_TOP

modules:
	+$(call xbuild,qcom/opensource/wlan/platform,WLAN_PLATFORM_ROOT=$(call xs,qcom/opensource/wlan/platform) CONFIG_CNSS_OUT_OF_TREE=y CONFIG_CNSS2=m CONFIG_CNSS2_QMI=y CONFIG_CNSS_QMI_SVC=m CONFIG_BUS_AUTO_SUSPEND=y CONFIG_CNSS2_SSR_DRIVER_DUMP=y CONFIG_CNSS2_SMMU_DB_SUPPORT=y CONFIG_CNSS_PLAT_IPC_QMI_SVC=m CONFIG_WCNSS_MEM_PRE_ALLOC=m CONFIG_CNSS_GENL=m CONFIG_CNSS_UTILS=m KCFLAGS="$(XKCFLAGS)")
	+$(call xbuild,qcom/opensource/wlan/qcacld-3.0,WLAN_ROOT=$(call xs,qcom/opensource/wlan/qcacld-3.0) WLAN_COMMON_ROOT=cmn WLAN_COMMON_INC=$(call xs,qcom/opensource/wlan/qcacld-3.0)/cmn WLAN_FW_API=$(call xs,qcom/opensource/wlan/fw-api) WLAN_PLATFORM_INC=$(call xs,qcom/opensource/wlan/platform)/inc CONFIG_QCA_CLD_WLAN_PROFILE=lahaina_gki_qca6490 WLAN_PROFILE=qca6490 DEVNAME=qca6490 MODNAME=wlan CONFIG_QCA_CLD_WLAN=m CONFIG_PANIC_ON_BUG=n CONFIG_WLAN_WARN_ON_ASSERT=n CONFIG_ATH_PROCFS_DIAG_SUPPORT=y KCFLAGS="$(XKCFLAGS)" KBUILD_EXTRA_SYMBOLS="$(call xsym,qcom/opensource/wlan/platform)")

modules_install:
	+$(call xinstall,qcom/opensource/wlan/platform)
	+$(call xinstall,qcom/opensource/wlan/qcacld-3.0)
