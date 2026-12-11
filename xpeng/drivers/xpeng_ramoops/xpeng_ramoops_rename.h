/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * xpeng_ramoops: force-included in every object of the module (Makefile -include).
 * Private names for the ram_core and Reed-Solomon code so nothing in the module
 * aliases the built-in ramoops / lib/reed_solomon symbols of vmlinux (the RS
 * API is not in any KMI list; this module carries its own copy, inventory B4 D1(b)).
 */
#ifndef XPENG_RAMOOPS_RENAME_H
#define XPENG_RAMOOPS_RENAME_H

#define persistent_ram_copies		xpeng_persistent_ram_copies
#define persistent_ram_ecc_string	xpeng_persistent_ram_ecc_string
#define persistent_ram_save_old		xpeng_persistent_ram_save_old
#define persistent_ram_write		xpeng_persistent_ram_write
#define persistent_ram_write_user	xpeng_persistent_ram_write_user
#define persistent_ram_old_size		xpeng_persistent_ram_old_size
#define persistent_ram_old		xpeng_persistent_ram_old
#define persistent_ram_free_old		xpeng_persistent_ram_free_old
#define persistent_ram_zap		xpeng_persistent_ram_zap
#define persistent_ram_free		xpeng_persistent_ram_free
#define persistent_ram_new		xpeng_persistent_ram_new

#define free_rs				xpeng_free_rs
#define init_rs_gfp			xpeng_init_rs_gfp
#define init_rs_non_canonical		xpeng_init_rs_non_canonical
#define encode_rs8			xpeng_encode_rs8
#define decode_rs8			xpeng_decode_rs8
#define encode_rs16			xpeng_encode_rs16
#define decode_rs16			xpeng_decode_rs16

#endif
