/* SPDX-License-Identifier: GPL-2.0 */
/* xpeng: double tap to wake arming, see touchscreen_mmi_class.c */
#ifndef _TOUCHSCREEN_MMI_DT2W_H
#define _TOUCHSCREEN_MMI_DT2W_H

struct ts_mmi_dev;

void ts_mmi_dt2w_suspend(struct ts_mmi_dev *touch_cdev);
void ts_mmi_dt2w_resume(struct ts_mmi_dev *touch_cdev);
bool ts_mmi_dt2w_clock_seen(void);
bool ts_mmi_dt2w_is_suspended(void);

#endif
