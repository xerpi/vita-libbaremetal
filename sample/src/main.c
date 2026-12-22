/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <baremetal/board.h>
#include <baremetal/cdram.h>
#include <baremetal/ctrl.h>
#include <baremetal/display.h>
#include <baremetal/draw.h>
#include <baremetal/font.h>
#include <baremetal/gpio.h>
#include <baremetal/i2c.h>
#include <baremetal/kbl.h>
#include <baremetal/pervasive.h>
#include <baremetal/syscon.h>
#include <baremetal/sysroot.h>
#include <baremetal/timer.h>
#include <baremetal/uart.h>
#include <baremetal/utils.h>
#include <baremetal/version.h>
#include "cards.h"
#include "input.h"
#include "sample_log.h"
#include "screen.h"
#include "status.h"
#include "tv.h"
#include "uart_cmd.h"
#include "usb_host.h"

/* One pass of the main loop */
#define SAMPLE_FRAME_US	       16000
/* The clock counts half seconds, redraw it every this many frames */
#define SAMPLE_CLOCK_FRAMES    10
/* The battery changes slowly, read it about once a second */
#define SAMPLE_BATTERY_FRAMES  60
/* The game card LED blinks over this many frames, lit for the first half */
#define SAMPLE_LED_FRAMES      10
/* L dims the panel and R brightens it, a sixteenth of the range a press */
#define SAMPLE_BRIGHTNESS_STEP (DISPLAY_BRIGHTNESS_MAX / 16)

/*
 * In a larger HDMI framebuffer, keep the layout clear of the edges a TV
 * crops, about 16 pixels on each side
 */
#define HDMI_MARGIN_X 40
#define HDMI_MARGIN_Y 32

/* Everything the sample keeps between frames */
struct sample_state {
	struct display display;
	struct screen screen;
	struct input_state input;
	struct tv_state tv;
	struct uart_cmd uart;
	struct usb_host usb_host;
	struct cards cards;
	bool handheld;
};

/* Clocks and resets of the blocks the sample uses first, then the log */
static void sample_init_hw(void)
{
	int uart_ret, syscon_ret;

	pervasive_gpio_clock_enable();
	pervasive_gpio_reset_disable();
	pervasive_uart_clock_enable(0);
	pervasive_uart_reset_disable(0);
	pervasive_i2c_clock_enable(1);
	pervasive_i2c_reset_disable(1);

	uart_ret = uart_init(SAMPLE_LOG_UART_BUS, SAMPLE_LOG_UART_BAUD);
	sample_log_init();

	LOG("Baremetal payload started!\n");

	cdram_enable();
	i2c_init_bus(I2C_BUS_1);
	syscon_ret = syscon_init();
	sample_log_init_usb();

	/* The USB log is on by now, without the UART it is the only one */
	if (uart_ret < 0)
		LOG("UART init failed\n");
	if (syscon_ret < 0)
		LOG("syscon does not answer\n");
}

/* The PSTV shows the framebuffer on HDMI, the handhelds on their panel */
static void sample_init_display(struct sample_state *st)
{
	if (!st->handheld)
		tv_init(&st->tv, &st->display);
	else if (display_init(&st->display, board_get()->display) < 0)
		LOG("The panel did not come up\n");
	display_set_framebuffer(&st->display, CDRAM_BASE, 0);

	/* Clear it all, then draw clear of the edges a TV crops */
	st->screen.fb = *display_get_current_config(&st->display);
	draw_fill_screen(&st->screen.fb, BLACK);
	if (st->screen.fb.width > SCREEN_WIDTH) {
		st->screen.fb.addr += 4 * (HDMI_MARGIN_Y * st->screen.fb.pitch +
					   HDMI_MARGIN_X);
		st->screen.fb.width -= 2 * HDMI_MARGIN_X;
		st->screen.fb.height -= 2 * HDMI_MARGIN_Y;
	}
}

/* What the panel says it is, from its DDB */
static void sample_draw_panel(const struct screen *screen,
			      const struct display *display)
{
	switch (display->type) {
	case DISPLAY_TYPE_OLED:
		if (!display->oled.panel) {
			screen_info(screen, LINE_PANEL, "Panel",
				    "OLED, no answer");
			break;
		}
		screen_info(screen, LINE_PANEL, "Panel",
			    "OLED, supplier 0x%04X revision 0x%04X",
			    display->oled.supplier_id, display->oled.revision);
		break;
	case DISPLAY_TYPE_LCD:
		screen_info(screen, LINE_PANEL, "Panel",
			    "LCD, supplier 0x%04X revision 0x%04X",
			    display->lcd.supplier_id,
			    display->lcd.supplier_elective_data);
		break;
	case DISPLAY_TYPE_HDMI:
		screen_info(screen, LINE_PANEL, "Panel", "none, HDMI");
		break;
	}
}

/* The fixed info at the top and the labels of the live lines */
static void sample_draw_layout(const struct sample_state *st,
			       const struct kbl_param *kbl_param)
{
	const struct screen *screen = &st->screen;

	font_draw_stringf(&screen->fb, TEXT_X, LINE(LINE_TITLE), WHITE,
			  "libbaremetal %s. Press Power to exit.",
			  libbaremetal_version);
	screen_info(screen, LINE_MODEL, "Model",
		    "company 0x%04X product 0x%04X sub 0x%04X",
		    kbl_param->pscode.company_code,
		    kbl_param->pscode.product_code,
		    kbl_param->pscode.product_sub_code);
	screen_info(screen, LINE_BOARD, "Board",
		    "hw 0x%08" PRIX32 "  syscon 0x%08" PRIX32
		    "  factory 0x%04X",
		    kbl_param->hardware_info, syscon_get_hardware_info(),
		    kbl_param->pscode.factory_code);
	sample_draw_panel(screen, &st->display);
	cards_draw_info(screen, &st->cards);
	if (st->handheld)
		input_draw_motion_info(screen, &st->input);
	else
		tv_draw_info(screen, &st->tv);

	draw_rectangle(&screen->fb, TEXT_X, LINE(LINE_RULE) + 8, TEXT_W, 2,
		       GREY);

	screen_label(screen, LINE_CLOCK, "Clock");
	screen_label(screen, LINE_BATTERY, "Battery");
	screen_label(screen, LINE_BUTTONS, "Buttons");
	if (st->handheld) {
		input_draw_handheld_layout(screen);
		screen_label(screen, LINE_USB, "USB");
		screen_label(screen, LINE_USB_INPUT, "UART RX");
	} else {
		usb_host_draw_label(screen, &st->usb_host);
	}
}

/* The state and counters of the USB serial port, and what the host sent */
static void sample_draw_usb(struct screen *screen)
{
	char usb_stats[VALUE_COLS + 1];

	sample_log_usb_stats(usb_stats, sizeof(usb_stats));
	screen_text(screen, LINE_USB, "serial port %s", sample_log_usb_state());
	screen_text(screen, LINE_USB_STATS, "%s", usb_stats);
	screen_text(screen, LINE_USB_INPUT, "%s", sample_log_usb_input());
}

/* Step the panel brightness on a new press of L or R */
static void sample_step_brightness(struct sample_state *st, uint32_t buttons)
{
	const uint32_t old = st->input.old_buttons;
	const uint32_t step = SAMPLE_BRIGHTNESS_STEP;
	uint32_t brightness = st->display.brightness;

	/* 1 is the dimmest, 0 would turn the panel off */
	if (CTRL_BUTTON_PRESSED(buttons, old, CTRL_L))
		brightness = brightness > step ? brightness - step : 1;
	else if (CTRL_BUTTON_PRESSED(buttons, old, CTRL_R))
		brightness = min(brightness + step, DISPLAY_BRIGHTNESS_MAX);
	else
		return;

	if (display_set_brightness(&st->display, brightness) < 0)
		LOG("Brightness 0x%" PRIX32 " failed\n", brightness);
	else
		LOG("Brightness 0x%" PRIX32 "\n", brightness);
}

/* Draw one frame of live readings, false once the sample should exit */
static bool sample_frame(struct sample_state *st, unsigned int frame)
{
	struct ctrl_data ctrl;

	if (ctrl_read(&ctrl) < 0)
		LOG("Controller read failed\n");

	if (frame % SAMPLE_CLOCK_FRAMES == 0)
		status_draw_clock(&st->screen);
	if (frame % SAMPLE_BATTERY_FRAMES == 0)
		status_draw_battery(&st->screen);
	cards_poll(&st->screen, &st->cards);
	if (!st->handheld)
		usb_host_poll(&st->screen, &st->usb_host);
	if (st->handheld)
		sample_step_brightness(st, ctrl.buttons);
	input_draw_buttons(&st->screen, &st->input, ctrl.buttons);

	if (st->handheld) {
		input_draw_sticks(&st->screen, &st->input, &ctrl);
		input_draw_motion(&st->screen, &st->input);
		input_draw_touch(&st->screen, &st->input);
	} else {
		tv_follow_hotplug(&st->screen, &st->tv);
	}
	if (st->tv.cec_on)
		tv_draw_remote(&st->screen, &st->tv);
	if (st->handheld)
		sample_draw_usb(&st->screen);

	return !CTRL_BUTTON_HELD(ctrl.buttons, CTRL_POWER) &&
	       !uart_cmd_poll(&st->uart);
}

/*
 * Wait out the rest of the frame, otherwise no touch data is reported. Run
 * the USB serial port meanwhile, a host plugged in gets enumerated and an
 * unplug takes the port off the bus.
 */
static void sample_wait_frame(void)
{
	const uint32_t start = timer_get_us();

	while (timer_get_us() - start < SAMPLE_FRAME_US)
		sample_log_poll();
}

int main(const struct kbl_param *kbl_param, uint32_t cpu_id)
{
	/* Off the stack, the USB controllers and their pipes are large */
	static struct sample_state st;
	unsigned int frame = 0;

	if (cpu_id != 0)
		while (1)
			wfe();

	board_init(kbl_param);
	sample_init_hw();

	/* The PSTV has no touch panels and no motion sensor, but HDMI */
	st.handheld = !sysroot_model_is_dolce();
	sample_init_display(&st);

	cards_probe(&st.cards);

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

	if (ctrl_set_analog_sampling(true) < 0)
		LOG("Analog stick sampling failed\n");

	if (st.handheld) {
		input_init_handheld(&st.input);
	} else {
		tv_start_cec(&st.tv);
		usb_host_init(&st.usb_host);
	}

	status_log_battery();

	LOG("Init done!\n");

	sample_draw_layout(&st, kbl_param);

	while (sample_frame(&st, frame)) {
		if (frame++ % SAMPLE_LED_FRAMES < SAMPLE_LED_FRAMES / 2)
			gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);
		else
			gpio_port_clear(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

		sample_wait_frame();
	}

	LOG("Exiting\n");
	sample_log_stop();

	if (st.handheld)
		input_fini_handheld(&st.input);
	else
		usb_host_fini(&st.usb_host);
	cards_fini(&st.cards);

	syscon_cold_reset();

	return 0;
}
