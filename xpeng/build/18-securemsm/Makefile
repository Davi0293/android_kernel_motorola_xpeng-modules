# xpeng ROM build step 18-securemsm: securemsm: qseecom, smcinvoke, tz_log, qcedev, qcrypto, hdcp, qrng
# (xpeng/build/xpeng.mk explains the layout)
include ../xpeng.mk

modules:
	+$(call xbuild,qcom/opensource/securemsm-kernel,SSG_MODULE_ROOT=$(call xs,qcom/opensource/securemsm-kernel) CONFIG_DISABLE_TEST_MODULES=y KCFLAGS="$(XKCFLAGS)")

modules_install:
	+$(call xinstall,qcom/opensource/securemsm-kernel)
