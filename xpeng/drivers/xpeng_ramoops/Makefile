# SPDX-License-Identifier: GPL-2.0-only
# xpeng_ramoops.ko: 6.6 fs/pstore/ram.c + ram_core.c (with the xpeng copies/ecc-block-size patch,
# 5.10 commit 9c11a54746ab) and a private lib/reed_solomon copy, as a module (PLAN §3 G1, B4 D1(b)).
obj-m := xpeng_ramoops.o
xpeng_ramoops-y := xpeng_ram.o xpeng_ram_core.o xpeng_rs.o
# Source dir for -I/-include: $(src) is absolute with an absolute M= (tools/k66 builds), relative to the
# kernel tree with LineageOS kernel.mk's relative M= (objects in the output tree, sources under $(srctree)).
XPENG_RAMOOPS_SRC := $(if $(filter /%,$(src)),$(src),$(srctree)/$(src))
ccflags-y += -include $(XPENG_RAMOOPS_SRC)/xpeng_ramoops_rename.h -I$(srctree)/fs/pstore
