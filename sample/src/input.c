/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <baremetal/utils.h>
#include "input.h"
#include "sample_log.h"

/* The boxes under the text, from the left */
#define STICK_BOX    68
#define STICK_L_X    TEXT_X
#define STICK_R_X    (STICK_L_X + STICK_BOX + 16)
#define TOUCH_BOX_W  (1920 / 8)
#define TOUCH_BOX_H  (1088 / 8)
#define TOUCH_F_X    (STICK_R_X + STICK_BOX + 32)
#define TOUCH_B_X    (TOUCH_F_X + TOUCH_BOX_W + 16)
/* The tilt and turn boxes, each with a strip beside it for the z axis */
#define MOTION_BOX   88
#define MOTION_STRIP BALL
#define TILT_X	     (TOUCH_B_X + TOUCH_BOX_W + 32)
#define TILT_Z_X     (TILT_X + MOTION_BOX + 4)
#define TURN_X	     (TILT_Z_X + MOTION_STRIP + 16)
#define TURN_Z_X     (TURN_X + MOTION_BOX + 4)
/* Box labels sit this far above their box */
#define BOX_LABEL_Y  (BOX_Y - 22)
/*
 * The readings that reach the box edges: 1 g at the 4 g full scale, and
 * about 250 degrees per second at the 2000 full scale
 */
#define ACCEL_EDGE   8192
#define GYRO_EDGE    4096

#define DOT  4
#define BALL 8

static const uint32_t touch_colors[] = {
	RED, GREEN, BLUE, YELLOW, WHITE, CYAN, ORANGE, PINK, LIME, PURPLE,
};

static const struct {
	uint32_t mask;
	const char *name;
} button_names[] = {
	{ CTRL_UP, "Up" },
	{ CTRL_RIGHT, "Right" },
	{ CTRL_DOWN, "Down" },
	{ CTRL_LEFT, "Left" },
	{ CTRL_TRIANGLE, "Triangle" },
	{ CTRL_CIRCLE, "Circle" },
	{ CTRL_CROSS, "Cross" },
	{ CTRL_SQUARE, "Square" },
	{ CTRL_SELECT, "Select" },
	{ CTRL_L, "L" },
	{ CTRL_R, "R" },
	{ CTRL_START, "Start" },
	{ CTRL_PSBUTTON, "PS" },
	{ CTRL_POWER, "Power" },
	{ CTRL_VOLUP, "Vol+" },
	{ CTRL_VOLDOWN, "Vol-" },
	{ CTRL_HEADPHONE, "Headphones" },
};

void input_init_handheld(struct input_state *input)
{
	if (touch_init(&input->touch) < 0)
		LOG("Touch init failed\n");
	if (touch_configure(&input->touch, TOUCH_PORT_ALL,
			    TOUCH_MAX_REPORT_FRONT,
			    TOUCH_MAX_REPORT_BACK) < 0 ||
	    touch_set_scan_interval(TOUCH_PORT_ALL,
				    TOUCH_SCAN_INTERVAL_NO_PAUSE,
				    TOUCH_SCAN_INTERVAL_NO_PAUSE) < 0) {
		LOG("Touch setup failed\n");
	}

	input->motion_ret = motion_init(&input->motion);
	if (input->motion_ret == 0)
		input->motion_ret = motion_start(&input->motion);
	motion_get_info(&input->motion, &input->motion_info);
	LOG("Motion init: %d\n", input->motion_ret);
}

void input_fini_handheld(struct input_state *input)
{
	if (input->motion_ret == 0 && motion_stop(&input->motion) < 0)
		LOG("Motion stop failed\n");
	if (motion_fini(&input->motion) < 0)
		LOG("Motion power off failed\n");
}

void input_draw_motion_info(const struct screen *screen,
			    const struct input_state *input)
{
	screen_info(screen, LINE_SENSOR, "Motion",
		    "%s, init %d, firmware 0x%04X",
		    input->motion_info.sensor == MOTION_SENSOR_ICM20608
			    ? "ICM-20608"
			    : "MCU",
		    input->motion_ret, input->motion_info.firmware_version);
}

void input_draw_handheld_layout(const struct screen *screen)
{
	screen_label(screen, LINE_STICKS, "Sticks");
	screen_label(screen, LINE_ACCEL, "Accel");
	screen_label(screen, LINE_TOUCH, "Touch");

	screen_label_at(screen, TOUCH_F_X, BOX_LABEL_Y, "Front");
	screen_label_at(screen, TOUCH_B_X, BOX_LABEL_Y, "Back");
	screen_frame(screen, TOUCH_F_X, BOX_Y, TOUCH_BOX_W, TOUCH_BOX_H, GREY);
	screen_frame(screen, TOUCH_B_X, BOX_Y, TOUCH_BOX_W, TOUCH_BOX_H, GREY);

	screen_label_at(screen, TILT_X, BOX_LABEL_Y, "Tilt");
	screen_label_at(screen, TURN_X, BOX_LABEL_Y, "Turn");
	screen_frame(screen, TILT_X, BOX_Y, MOTION_BOX, MOTION_BOX, GREY);
	screen_frame(screen, TILT_Z_X, BOX_Y, MOTION_STRIP, MOTION_BOX, GREY);
	screen_frame(screen, TURN_X, BOX_Y, MOTION_BOX, MOTION_BOX, GREY);
	screen_frame(screen, TURN_Z_X, BOX_Y, MOTION_STRIP, MOTION_BOX, GREY);

	screen_label_at(screen, STICK_L_X, BOX_LABEL_Y, "Sticks");
	screen_frame(screen, STICK_L_X, BOX_Y, STICK_BOX, STICK_BOX, GREY);
	screen_frame(screen, STICK_R_X, BOX_Y, STICK_BOX, STICK_BOX, GREY);
}

void input_draw_buttons(struct screen *screen, struct input_state *input,
			uint32_t buttons)
{
	char line[2][64] = { "", "" };
	int len[2] = { 0, 0 };

	for (int i = 0; i < ARRAY_SIZE(button_names); i++) {
		int l;

		if (CTRL_BUTTON_PRESSED(buttons, input->old_buttons,
					button_names[i].mask)) {
			LOG("Button %s\n", button_names[i].name);
		}
		if (!CTRL_BUTTON_HELD(buttons, button_names[i].mask))
			continue;

		l = len[0] + strlen(button_names[i].name) < 48 ? 0 : 1;
		len[l] += snprintf(&line[l][len[l]], sizeof(line[l]) - len[l],
				   "%s ", button_names[i].name);
	}
	input->old_buttons = buttons;

	screen_text(screen, LINE_BUTTONS, "%s", line[0]);
	screen_text(screen, LINE_BUTTONS_MORE, "%s", line[1]);
}

void input_draw_sticks(struct screen *screen, struct input_state *input,
		       const struct ctrl_data *ctrl)
{
	screen_text(screen, LINE_STICKS, "left %3u %3u   right %3u %3u",
		    ctrl->lx, ctrl->ly, ctrl->rx, ctrl->ry);

	screen_dot(screen, &input->sticks[0], STICK_L_X + ctrl->lx / 4,
		   BOX_Y + ctrl->ly / 4, DOT, true, ORANGE);
	screen_dot(screen, &input->sticks[1], STICK_R_X + ctrl->rx / 4,
		   BOX_Y + ctrl->ry / 4, DOT, true, CYAN);
}

static void draw_touch_points(const struct screen *screen, struct dot *dots,
			      int max, int box_x,
			      const struct touch_report *points, int num,
			      int color_base)
{
	for (int i = 0; i < max; i++) {
		int x = 0, y = 0;

		if (i < num) {
			x = points[i].x / 8;
			y = points[i].y / 8;
			x = min(x, TOUCH_BOX_W - DOT);
			y = min(y, TOUCH_BOX_H - DOT);
		}
		screen_dot(screen, &dots[i], box_x + x, BOX_Y + y, DOT, i < num,
			   touch_colors[(color_base + i) %
					ARRAY_SIZE(touch_colors)]);
	}
}

void input_draw_touch(struct screen *screen, struct input_state *input)
{
	struct touch_data touch;

	if (touch_read(TOUCH_PORT_ALL, &touch) < 0)
		LOG("Touch read failed\n");

	draw_touch_points(screen, input->touches, TOUCH_MAX_REPORT_FRONT,
			  TOUCH_F_X, touch.front, touch.num_front, 0);
	draw_touch_points(screen, &input->touches[TOUCH_MAX_REPORT_FRONT],
			  TOUCH_MAX_REPORT_BACK, TOUCH_B_X, touch.back,
			  touch.num_back, touch.num_front);

	if (touch.num_front) {
		screen_text(screen, LINE_TOUCH,
			    "front %" PRIu32
			    "  id %02d force %03d at %4d %4d   back %" PRIu32,
			    touch.num_front, touch.front[0].id,
			    touch.front[0].force, touch.front[0].x,
			    touch.front[0].y, touch.num_back);
	} else {
		screen_text(screen, LINE_TOUCH, "front 0%32s back %" PRIu32, "",
			    touch.num_back);
	}
}

/* Where a reading puts a ball in a box: zero in the middle, edge at the edge */
static int motion_pos(int value, int edge)
{
	const int half = (MOTION_BOX - BALL) / 2;
	int pos = value * half / edge;

	pos = min(pos, half);
	pos = max(pos, -half);
	return half + pos;
}

void input_draw_motion(struct screen *screen, struct input_state *input)
{
	struct motion_sample *last = &input->motion_last;
	struct motion_sample motion[16];
	const int motion_num =
		motion_read(&input->motion, motion, ARRAY_SIZE(motion));

	for (int i = 0; i < motion_num; i++) {
		if (motion[i].flags & MOTION_SAMPLE_ACCEL) {
			memcpy(last->accel, motion[i].accel,
			       sizeof(last->accel));
		}
		if (motion[i].flags & MOTION_SAMPLE_GYRO)
			memcpy(last->gyro, motion[i].gyro, sizeof(last->gyro));
	}

	screen_text(screen, LINE_ACCEL, "%6d %6d %6d  gyro %6d %6d %6d",
		    last->accel[0], last->accel[1], last->accel[2],
		    last->gyro[0], last->gyro[1], last->gyro[2]);

	/* The sensor x axis runs along the screen height, y along its width */
	screen_dot(screen, &input->tilt,
		   TILT_X + motion_pos(last->accel[1], ACCEL_EDGE),
		   BOX_Y + motion_pos(-last->accel[0], ACCEL_EDGE), BALL, true,
		   YELLOW);
	screen_dot(screen, &input->tilt_z, TILT_Z_X,
		   BOX_Y + motion_pos(last->accel[2], ACCEL_EDGE), BALL, true,
		   YELLOW);
	screen_dot(screen, &input->turn,
		   TURN_X + motion_pos(last->gyro[0], GYRO_EDGE),
		   BOX_Y + motion_pos(last->gyro[1], GYRO_EDGE), BALL, true,
		   PINK);
	screen_dot(screen, &input->turn_z, TURN_Z_X,
		   BOX_Y + motion_pos(last->gyro[2], GYRO_EDGE), BALL, true,
		   PINK);
}
