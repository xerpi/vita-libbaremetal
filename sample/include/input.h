/* SPDX-License-Identifier: MIT */
#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>
#include <baremetal/ctrl.h>
#include <baremetal/motion.h>
#include <baremetal/touch.h>
#include "screen.h"

/* The input readings kept between frames */
struct input_state {
	uint32_t old_buttons;
	struct dot sticks[2];
	struct touch_device touch;
	struct dot touches[TOUCH_MAX_REPORT_FRONT + TOUCH_MAX_REPORT_BACK];
	struct motion_device motion;
	struct motion_info motion_info;
	int motion_ret;
	struct motion_sample motion_last;
	/* The ball and the turn dot, then their z markers */
	struct dot tilt;
	struct dot tilt_z;
	struct dot turn;
	struct dot turn_z;
};

/* Start the touch panels and the motion sensor of a handheld */
void input_init_handheld(struct input_state *input);
void input_fini_handheld(struct input_state *input);
/* The motion sensor line of the fixed info */
void input_draw_motion_info(const struct screen *screen,
			    const struct input_state *input);
/* The labels and boxes of the stick, touch and motion readings */
void input_draw_handheld_layout(const struct screen *screen);

/* The held buttons by name, on two lines, and the new presses in the log */
void input_draw_buttons(struct screen *screen, struct input_state *input,
			uint32_t buttons);
/* Stick values and a dot in a box for each stick */
void input_draw_sticks(struct screen *screen, struct input_state *input,
		       const struct ctrl_data *ctrl);
/* The touches of both panels, scaled into their boxes */
void input_draw_touch(struct screen *screen, struct input_state *input);
/*
 * The newest accelerometer and gyroscope values. The ball rolls to the lower
 * side, the turn dot moves with the turn rate.
 */
void input_draw_motion(struct screen *screen, struct input_state *input);

#endif
