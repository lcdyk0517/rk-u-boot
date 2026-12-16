/*
 * (C) Copyright 2017 Rockchip Electronics Co., Ltd
 *
 * SPDX-License-Identifier:     GPL-2.0+
 */

#ifndef VIDEO_ROCKCHIP_H
#define VIDEO_ROCKCHIP_H

#ifdef CONFIG_ROCKCHIP_VIDCONSOLE
#define DRM_ROCKCHIP_FB_SIZE	\
	CONFIG_ROCKCHIP_VIDCONSOLE_MEM_RESERVED_SIZE_MBYTES * 1024 * 1024
#define DRM_ROCKCHIP_FB_WIDTH		CONFIG_ROCKCHIP_VIDCONSOLE_WIDTH
#define DRM_ROCKCHIP_FB_HEIGHT		CONFIG_ROCKCHIP_VIDCONSOLE_HEIGHT
#define DRM_ROCKCHIP_FB_BPP		CONFIG_ROCKCHIP_VIDCONSOLE_BPP
#else
#define DRM_ROCKCHIP_FB_SIZE		0
#define DRM_ROCKCHIP_FB_WIDTH		0
#define DRM_ROCKCHIP_FB_HEIGHT		0
#define DRM_ROCKCHIP_FB_BPP		VIDEO_BPP32
#endif

#define MEMORY_POOL_SIZE	CONFIG_DRM_MEM_RESERVED_SIZE_MBYTES * 1024 * 1024

int rockchip_show_bmp(const char *bmp);
int rockchip_show_logo(void);
void rockchip_display_fixup(void *blob);

#ifdef CONFIG_ROCKCHIP_DISTRO_LOGO
/*
 * Without a serial port the kernel command line is the only place to report
 * what became of the display: the steps are collected and end up as
 * "uboot.disp=<step>:<result>,..." at the end of the command line, where a
 * result of 0 means that the step worked. The drivers add what the hardware
 * says once the logo should be on (the PWM of the backlight, the panel
 * GPIOs, the VOP, the DSI host).
 */
void rockchip_display_trace(const char *step, int result);
void rockchip_display_tracef(const char *step, const char *fmt, ...);
void rockchip_display_add_bootargs(void);
const char *rockchip_display_trace_str(void);
#else
static inline void rockchip_display_trace(const char *step, int result) {}
static inline void rockchip_display_tracef(const char *step, const char *fmt, ...) {}
static inline void rockchip_display_add_bootargs(void) {}
static inline const char *rockchip_display_trace_str(void) { return ""; }
#endif

#endif
