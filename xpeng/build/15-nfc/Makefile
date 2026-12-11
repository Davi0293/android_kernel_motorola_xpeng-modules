# xpeng ROM build step 15-nfc: NFC: ST21NFC stm_nfc_i2c
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,st/opensource/driver,NFC_ROOT=$(call xs,st/opensource/driver) KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,st/opensource/driver)
