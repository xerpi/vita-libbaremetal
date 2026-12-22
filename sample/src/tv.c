/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include <baremetal/display.h>
#include "sample_log.h"
#include "tv.h"

/* As many of the last keys as fit on the line */
#define TV_HISTORY_TEXT_SIZE 49
/* A key press and its release come in frames of their own */
#define TV_CEC_POLLS	     4

void tv_init(struct tv_state *tv, struct display *display)
{
	tv->cec_ret = -1;
	if (display_init(display, DISPLAY_TYPE_HDMI) < 0)
		LOG("HDMI started without a TV or HDCP\n");
	hdmi_hotplug_init(&tv->hotplug, DSI_VIC_720P60);
}

static int start_cec(struct tv_state *tv)
{
	const int ret = cec_init(&tv->cec, "PS TV");

	if (ret == 0)
		cec_set_active_source(&tv->cec);
	tv->cec_on = ret == 0;
	LOG("CEC init: %d, address %u\n", ret, tv->cec.log_addr);
	return ret;
}

void tv_start_cec(struct tv_state *tv)
{
	if (hdmi_get_hpd_state())
		tv->cec_ret = start_cec(tv);
}

void tv_draw_info(const struct screen *screen, const struct tv_state *tv)
{
	const struct cec_device *cec = &tv->cec;

	/* Clear what an earlier state left */
	screen_clear_info(screen, LINE_SENSOR);

	if (tv->cec_on) {
		screen_info(screen, LINE_SENSOR, "CEC",
			    "address %u, physical %u.%u.%u.%u", cec->log_addr,
			    cec->phys_addr >> 12, (cec->phys_addr >> 8) & 0xF,
			    (cec->phys_addr >> 4) & 0xF, cec->phys_addr & 0xF);
		screen_label(screen, LINE_REMOTE, "Remote");
		screen_label(screen, LINE_REMOTE_LAST, "Last");
	} else {
		screen_info(screen, LINE_SENSOR, "CEC", "off, %s",
			    tv->cec_ret == -1 && hdmi_get_hpd_state()
				    ? "no free address"
				    : "no TV plugged in");
	}
}

void tv_follow_hotplug(const struct screen *screen, struct tv_state *tv)
{
	switch (hdmi_hotplug_poll(&tv->hotplug)) {
	case HDMI_HOTPLUG_UNPLUGGED:
		LOG("HDMI unplugged\n");
		return;
	case HDMI_HOTPLUG_CONNECTED:
		LOG("HDMI connected\n");
		break;
	case HDMI_HOTPLUG_CONNECT_FAILED:
		LOG("HDMI connected without HDCP\n");
		break;
	case HDMI_HOTPLUG_NONE:
		return;
	}

	/* The TV may sit on another port now, start again for its address */
	tv->cec_ret = start_cec(tv);
	tv_draw_info(screen, tv);
}

/* Read what the TV sent: key presses and releases, and standby requests */
static void poll_cec(struct tv_state *tv)
{
	struct cec_event ev;

	for (int i = 0; i < TV_CEC_POLLS; i++) {
		cec_poll(&tv->cec, &ev);
		if (ev.type == CEC_EVENT_NONE)
			continue;
		if (ev.type == CEC_EVENT_KEY_PRESSED) {
			LOG("CEC key %s\n", cec_ui_cmd_name(ev.key));
			tv->key_held = true;
			tv->key = ev.key;
			for (int k = TV_KEY_HISTORY - 1; k > 0; k--)
				tv->key_history[k] = tv->key_history[k - 1];
			tv->key_history[0] = ev.key;
			if (tv->keys < TV_KEY_HISTORY)
				tv->keys++;
		} else if (ev.type == CEC_EVENT_KEY_RELEASED) {
			tv->key_held = false;
		} else if (ev.type == CEC_EVENT_STANDBY) {
			LOG("CEC standby from %u\n", ev.from);
		}
	}
}

void tv_draw_remote(struct screen *screen, struct tv_state *tv)
{
	char history[TV_HISTORY_TEXT_SIZE] = "";
	int len = 0;

	poll_cec(tv);

	for (int i = 0; i < tv->keys; i++) {
		const char *name = cec_ui_cmd_name(tv->key_history[i]);

		if (len + strlen(name) + 2 >= sizeof(history))
			break;
		len += snprintf(&history[len], sizeof(history) - len, "%s  ",
				name);
	}

	screen_text(screen, LINE_REMOTE, "%s",
		    tv->key_held ? cec_ui_cmd_name(tv->key) : "");
	screen_text(screen, LINE_REMOTE_LAST, "%s", history);
}
