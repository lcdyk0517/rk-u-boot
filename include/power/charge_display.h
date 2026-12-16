/*
 * (C) Copyright 2017 Rockchip Electronics Co., Ltd
 *
 * SPDX-License-Identifier:     GPL-2.0+
 */

#ifndef _CHARGE_DISPLAY_H_
#define _CHARGE_DISPLAY_H_

struct dm_charge_display_ops {
	int (*show)(struct udevice *dev);
};

#define CHARGE_TRACE_SIZE 512
#define CHARGE_TRACE_VERSION "v1"

int charge_display(void);
int charge_display_show(struct udevice *dev);
#ifdef CONFIG_DM_CHARGE_DISPLAY
/* Record a stage of the charge animation, for a board without a serial port */
void charge_display_trace(const char *stage, int value);
void charge_display_add_bootargs(void);
/*
 * The charger lost in the charge animation: how many polls of the animation
 * went without it, and what the PMIC's SYS_STS, the DC pin and the USB
 * voltage read at that moment; 0 when there was none.
 */
int charge_display_charge_lost(int *sys_sts, int *dc, int *usb_mv);
#else
static inline void charge_display_trace(const char *stage, int value) {}
static inline void charge_display_add_bootargs(void) {}
static inline int charge_display_charge_lost(int *sys_sts, int *dc, int *usb_mv)
{
	return 0;
}
#endif

#endif
