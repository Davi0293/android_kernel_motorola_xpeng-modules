# External kernel module build helper for Motorola Moto G200 (xpeng)

XSTEP := $(notdir $(patsubst %/,%,$(M)))
XREL := $(patsubst %/xpeng/build/$(XSTEP),%,$(M))
XABS := $(abspath $(KERNEL_SRC)/$(XREL))
ifeq ($(XREL),$(M))
$(error xpeng/build: M=$(M) is not <root>/xpeng/build/<step>)
endif

xm = $(XREL)/$(1)
xs = $(XABS)/$(1)
xsym = $(XREL)/$(1)/Module.symvers

XKCFLAGS := $(KCFLAGS)
XLEGACY_CFLAGS := -ferror-limit=0 -fstrict-flex-arrays=0 -Wno-error=format -Werror=format-insufficient-args \
	-Werror=format-extra-args -Wno-error=fortify-source -Wno-error=array-bounds -Wno-error=implicit-fallthrough

xbuild = $(MAKE) -C $(KERNEL_SRC) M=$(call xm,$(1)) $(2) modules
xinstall = $(MAKE) -C $(KERNEL_SRC) M=$(call xm,$(1)) modules_install

.PHONY: all modules modules_install clean
all: modules
