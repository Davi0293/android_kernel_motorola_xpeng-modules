# xpeng (moto g200, lahaina) external modules for the ROM build (LineageOS vendor/lineage build/tasks/kernel.mk).
#
# The device tree lists one directory per build step, in dependency order:
#   TARGET_KERNEL_EXT_MODULE_ROOT := kernel/motorola/xpeng-modules
#   TARGET_KERNEL_EXT_MODULES := xpeng/build/<step> ...
# and kernel.mk runs, for each step,
#   make -C <root>/xpeng/build/<step> M=<root relative to the kernel>/xpeng/build/<step> KERNEL_SRC=<kernel> O=<out>
#   make ... INSTALL_MOD_PATH=<staging> INSTALL_MOD_STRIP=1 modules_install
# A step builds one or more source directories of this repository with make -C $(KERNEL_SRC) M=<dir>: relative
# M= puts the objects in the output tree (<out>/../<root name>/<dir>) and finds the sources through $(srctree).
# The options are those of the xpeng 6.6 port's own scripts (tools/k66/build-*.sh), per directory.

XSTEP := $(notdir $(patsubst %/,%,$(M)))
# this repository: relative to the kernel tree (for M= and Module.symvers) and absolute (for -I and *_ROOT)
XREL := $(patsubst %/xpeng/build/$(XSTEP),%,$(M))
XABS := $(abspath $(KERNEL_SRC)/$(XREL))
ifeq ($(XREL),$(M))
$(error xpeng/build: M=$(M) is not <root>/xpeng/build/<step>)
endif

# $(call xm,<dir>): M= of a source dir; $(call xs,<dir>): its absolute source dir;
# $(call xsym,<dir>): its Module.symvers in the output tree (modpost runs in the output tree, KERNEL_OUT)
xm = $(XREL)/$(1)
xs = $(XABS)/$(1)
xsym = $(XREL)/$(1)/Module.symvers

# KCFLAGS from TARGET_KERNEL_ADDITIONAL_FLAGS (-D__ANDROID_COMMON_KERNEL__, as the kernel itself)
XKCFLAGS := $(KCFLAGS)
# clang flags of the 5.4/5.10-era techpacks (tools/k66/build-{audio,video,cvp,camera}.sh)
XLEGACY_CFLAGS := -ferror-limit=0 -fstrict-flex-arrays=0 -Wno-error=format -Werror=format-insufficient-args \
	-Werror=format-extra-args -Wno-error=fortify-source -Wno-error=array-bounds -Wno-error=implicit-fallthrough

# $(call xbuild,<dir>,<make options>) / $(call xinstall,<dir>); recipe lines start with "+" (the $(MAKE) inside the
# macro is not visible to make, so without it the sub-make gets no jobserver and runs -j1)
xbuild = $(MAKE) -C $(KERNEL_SRC) M=$(call xm,$(1)) $(2) modules
xinstall = $(MAKE) -C $(KERNEL_SRC) M=$(call xm,$(1)) modules_install

.PHONY: all modules modules_install clean
all: modules
