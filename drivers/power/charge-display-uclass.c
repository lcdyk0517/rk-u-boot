/*
 * (C) Copyright 2017 Rockchip Electronics Co., Ltd
 *
 * SPDX-License-Identifier:     GPL-2.0+
 */

#include <command.h>
#include <common.h>
#include <dm.h>
#include <power/charge_display.h>

/*
 * The charger lost in the charge animation, for the stamp of uboot.log: a
 * boot that ends in a shutdown leaves nothing else of its trace once the
 * next boot has written the file, and a console whose charger comes and
 * goes with the load of the display boots and switches off without end.
 * The gauge marks "lost:0" and then what it read at that moment (SYS_STS,
 * the DC pin, the USB voltage); the animation counts the polls without the
 * charger in "lost:1", "lost:2", ...
 */
static int trace_lost;		/* polls of the animation without the charger */
static bool trace_loss_open;	/* "lost:0" came; the registers follow */
static bool trace_loss_have;	/* they came */
static int trace_loss_sys, trace_loss_dc, trace_loss_mv;

/*
 * The end of the name of the mark that starts at "mark": the first of ':'
 * and ',' after it, or the end of the trace.
 */
static char *charge_trace_name_end(char *mark)
{
	char *colon = strchr(mark, ':');
	char *comma = strchr(mark, ',');

	if (colon && (!comma || colon < comma))
		return colon;
	return comma ? comma : mark + strlen(mark);
}

/* the mark after the one that starts at "mark", or the end of the trace */
static char *charge_trace_next(char *mark)
{
	char *comma = strchr(mark, ',');

	return comma ? comma + 1 : mark + strlen(mark);
}

/*
 * The oldest mark that a later one has the name of, or, when "stage" is
 * given, the oldest mark of that name.
 */
static char *charge_trace_oldest(char *trace, char *end,
				 const char *stage, int stage_len)
{
	char *at, *name_end, *other, *other_end;

	for (at = trace; at < end; at = charge_trace_next(at)) {
		name_end = charge_trace_name_end(at);
		if (name_end == at)
			continue;
		if (stage_len && name_end - at == stage_len &&
		    !strncmp(at, stage, stage_len))
			return at;
		for (other = charge_trace_next(name_end); other < end;
		     other = charge_trace_next(other)) {
			other_end = charge_trace_name_end(other);
			if (other_end - other == name_end - at &&
			    !strncmp(other, at, name_end - at))
				return at;
		}
	}

	return NULL;
}

void charge_display_trace(const char *stage, int value)
{
	const char *old = env_get("charge_trace");
	char trace[CHARGE_TRACE_SIZE];
	char mark[48];
	char *end, *next, *drop;
	int len;

	len = snprintf(mark, sizeof(mark), ",%s:%d", stage, value);
	if (len < 0 || len >= (int)sizeof(mark))
		return;

	if (!strcmp(stage, "lost")) {
		if (value > 0) {
			trace_lost = value;
		} else {
			trace_loss_open = true;
			trace_loss_have = false;
		}
	} else if (trace_loss_open) {
		if (!strcmp(stage, "sys-sts")) {
			trace_loss_sys = value;
		} else if (!strcmp(stage, "dc")) {
			trace_loss_dc = value;
		} else if (!strcmp(stage, "usb-mv")) {
			trace_loss_mv = value;
			trace_loss_open = false;
			trace_loss_have = true;
		}
	}

	if (!old)
		old = CHARGE_TRACE_VERSION;
	if (strlen(old) + len < sizeof(trace)) {
		snprintf(trace, sizeof(trace), "%s%s", old, mark);
		env_set("charge_trace", trace);
		return;
	}

	/*
	 * The marks stand in the order they happened, and a long charge
	 * makes more of them than fit here: a "minv" for every new lowest
	 * voltage, a "toggles" for every press of the power key. What came
	 * after that was not recorded at all, such as the "lost" and
	 * "return" at the end of a session. So when it is full, the oldest
	 * mark that a later mark has superseded gives way, and when nothing
	 * is superseded the earlier value of this stage: every stage keeps
	 * its latest value, and the end of the trace is complete.
	 */
	snprintf(trace, sizeof(trace), "%s", old);
	while (strlen(trace) + len >= sizeof(trace)) {
		end = trace + strlen(trace);
		drop = charge_trace_oldest(trace, end, NULL, 0);
		if (!drop)
			drop = charge_trace_oldest(trace, end, stage,
						   strlen(stage));
		if (!drop)
			return;

		next = charge_trace_next(drop);
		if (next < end) {
			/* a later mark follows it, so a comma does too */
			memmove(drop, next, end - next + 1);
		} else {
			/* the last one: the comma before it goes with it */
			drop[-1] = '\0';
		}
	}
	strcat(trace, mark);
	env_set("charge_trace", trace);
}

int charge_display_charge_lost(int *sys_sts, int *dc, int *usb_mv)
{
	if (!trace_lost || !trace_loss_have)
		return 0;

	*sys_sts = trace_loss_sys;
	*dc = trace_loss_dc;
	*usb_mv = trace_loss_mv;

	return trace_lost;
}

void charge_display_add_bootargs(void)
{
	const char *trace = env_get("charge_trace");
	char argument[CHARGE_TRACE_SIZE + 16];

	if (!trace)
		return;
	snprintf(argument, sizeof(argument), "uboot.charge=%s", trace);
	env_update("bootargs", argument);
}

int charge_display_show(struct udevice *dev)
{
	const struct dm_charge_display_ops *ops = dev_get_driver_ops(dev);

	if (!ops || !ops->show)
		return -ENOSYS;

	return ops->show(dev);
}

int charge_display(void)
{
	struct udevice *dev;
	int ret;

	env_set("charge_trace", CHARGE_TRACE_VERSION);
	trace_lost = 0;
	trace_loss_open = false;
	trace_loss_have = false;
	ret = uclass_get_device(UCLASS_CHARGE_DISPLAY, 0, &dev);
	charge_display_trace("display", ret);
	if (ret) {
		printf("Get charge display failed, ret=%d\n", ret);
		return ret;
	}

	ret = charge_display_show(dev);
	charge_display_trace("return", ret);

	return ret;
}

UCLASS_DRIVER(charge_display) = {
	.id	= UCLASS_CHARGE_DISPLAY,
	.name	= "charge_display",
};
