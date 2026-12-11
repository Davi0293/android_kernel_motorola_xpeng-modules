# xpeng ROM build step 03-rproc-boot: xpeng_rproc_boot: boot_adsp / msm_subsys / subsys_modem nodes for the 5.4-era vendor
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,xpeng/drivers/xpeng_rproc_boot,KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,xpeng/drivers/xpeng_rproc_boot)
