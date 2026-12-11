# xpeng ROM build step 08-bt: Bluetooth: btpower + bt_fm_slim (BT SCO / A2DP offload codec on the LPASS SLIMbus)
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,qcom/opensource/bt-kernel,CONFIG_MSM_BT_POWER=m CONFIG_BTFM_SLIM=m BT_ROOT=$(call xs,qcom/opensource/bt-kernel) KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,qcom/opensource/bt-kernel)
