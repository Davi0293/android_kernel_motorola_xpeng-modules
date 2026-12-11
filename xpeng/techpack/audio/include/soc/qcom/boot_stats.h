/* SPDX-License-Identifier: GPL-2.0 */
/* xpeng 5.10: boot markers are not available; no-ops as in 5.4 !BOOT_STATS */
#ifndef __XPENG_BOOT_STATS_H
#define __XPENG_BOOT_STATS_H
static inline void place_marker(const char *name) { }
static inline void update_marker(const char *name) { }
static inline void destroy_marker(const char *name) { }
static inline int boot_marker_enabled(void) { return 0; }
#endif
