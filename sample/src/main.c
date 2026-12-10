/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <baremetal/pervasive.h>
#include <baremetal/cdram.h>
#include <baremetal/gpio.h>
#include <baremetal/i2c.h>
#include <baremetal/syscon.h>
#include <baremetal/kbl.h>
#include <baremetal/sysroot.h>
#include <baremetal/display.h>
#include <baremetal/ctrl.h>
#include <baremetal/touch.h>
#include <baremetal/msif.h>
#include <baremetal/draw.h>
#include <baremetal/font.h>
#include <baremetal/timer.h>
#include <baremetal/utils.h>
#include "log.h"

static const uint8_t msif_key[32] = { 0xD4, 0x19, 0xA2, 0xEB, 0x9D, 0x61, 0xA5,
				      0x2F, 0x4F, 0xA2, 0x8B, 0x27, 0xE3, 0x2F,
				      0xCD, 0xD7, 0xE0, 0x04, 0x8D, 0x44, 0x3D,
				      0x63, 0xC9, 0x2C, 0x0B, 0x27, 0x13, 0x55,
				      0x41, 0xD9, 0x2E, 0xC4 };

int main(struct kbl_param *kbl_param, uint32_t cpu_id)
{
	if (cpu_id != 0) {
		while (1)
			wfe();
	}

	sysroot_init(kbl_param);

	pervasive_clock_enable_gpio();
	pervasive_reset_exit_gpio();
	pervasive_clock_enable_uart(0);
	pervasive_reset_exit_uart(0);
	pervasive_clock_enable_i2c(1);
	pervasive_reset_exit_i2c(1);

	uart_init(0, 115200);

	LOG("Baremetal payload started!\n");

	cdram_enable();
	i2c_init_bus(I2C_BUS_1);
	syscon_init();

	if (sysroot_model_is_dolce())
		display_init(DISPLAY_TYPE_HDMI);
	else if (sysroot_panel_is_lcd())
		display_init(DISPLAY_TYPE_LCD);
	else
		display_init(DISPLAY_TYPE_OLED);

	if (pervasive_msif_get_card_insert_state() && (msif_key[0] != 0)) {
		msif_init();
		syscon_msif_set_power(true);
		msif_setup(msif_key);
		LOG("MS auth done!\n");

		uint8_t sector[MS_SECTOR_SIZE];
		msif_read_sector(0, sector);
		LOG_BUFFER("MBR:", sector, MS_SECTOR_SIZE);
	}

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

	ctrl_set_analog_sampling(true);

	touch_init();
	touch_configure(TOUCH_PORT_FRONT | TOUCH_PORT_BACK,
			TOUCH_MAX_REPORT_FRONT, TOUCH_MAX_REPORT_BACK);
	touch_set_sampling_cycle(TOUCH_PORT_FRONT | TOUCH_PORT_BACK, 0xFF,
				 0xFF);

	LOG("Init done!\n");

	draw_fill_screen(BLACK);

	draw_rectangle(50, 50, 100, 100, RED);
	draw_rectangle(50 + 150, 50, 100, 100, GREEN);
	draw_rectangle(50 + 2 * 150, 50, 100, 100, BLUE);
	font_draw_string(10, 10, WHITE, "Hello world from baremetal!");
	font_draw_stringf(50, 60, WHITE, "Company code: 0x%04X",
			  kbl_param->pscode.company_code);
	font_draw_stringf(50, 80, WHITE, "Product code: 0x%04X",
			  kbl_param->pscode.product_code);
	font_draw_stringf(50, 100, WHITE, "Product sub code: 0x%04X",
			  kbl_param->pscode.product_sub_code);
	font_draw_stringf(50, 120, WHITE, "Factory code: 0x%04X",
			  kbl_param->pscode.factory_code);
	font_draw_stringf(50, 140, WHITE, "Hardware info: 0x%08" PRIX32,
			  kbl_param->hardware_info);

	font_draw_stringf(50, 180, WHITE, "Memory Card inserted: %d",
			  pervasive_msif_get_card_insert_state());

	font_draw_stringf(50, 200, WHITE, "Syscon hardware info: 0x%08" PRIX32,
			  syscon_get_hardware_info());

	while (1) {
		static int i = 0;

		struct ctrl_data ctrl;
		ctrl_read(&ctrl);

		draw_rectangle(960 / 2 + ctrl.lx - 128,
			       544 / 2 + ctrl.ly - 128 - 4, 8, 8, ORANGE);
		draw_rectangle(960 / 2 + ctrl.rx - 128,
			       544 / 2 + ctrl.ry - 128 - 4, 8, 8, CYAN);

		static const uint32_t colors[] = {
			RED,  GREEN,  BLUE, YELLOW, WHITE,
			CYAN, ORANGE, PINK, LIME,   PURPLE,
		};

		struct touch_data touch;
		touch_read(TOUCH_PORT_FRONT | TOUCH_PORT_BACK, &touch);

		for (int i = 0; i < touch.num_front; i++) {
			draw_rectangle(
				(touch.front[i].x * 960) / 1920,
				(touch.front[i].y * 544) / 1088, 6, 6,
				colors[i % (sizeof(colors) / sizeof(*colors))]);
		}

		for (int i = 0; i < touch.num_back; i++) {
			draw_rectangle(
				(touch.back[i].x * 960) / 1920,
				(touch.back[i].y * 544) / 1088, 6, 6,
				colors[(touch.num_front + i) %
				       (sizeof(colors) / sizeof(*colors))]);
		}

		font_draw_stringf(670, 10, WHITE, "%02d %03d %04d %04d",
				  touch.front[0].id, touch.front[0].force,
				  touch.front[0].x, touch.front[0].y);

		if (CTRL_BUTTON_HELD(ctrl.buttons, CTRL_POWER))
			break;

		if (i++ % 10 < 5)
			gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);
		else
			gpio_port_clear(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

		/* Add some delay between iterations, otherwise no touch data is reported */
		mdelay(16);
	}

	syscon_reset_device(SYSCON_RESET_TYPE_COLD_RESET, 0);

	return 0;
}
