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
#include <baremetal/motion.h>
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

#define MSIF_TEST_SECTORS 64

static alignas(MSIF_DMA_ALIGN) uint8_t
	msif_fifo_buf[MSIF_TEST_SECTORS * MS_SECTOR_SIZE];
static alignas(MSIF_DMA_ALIGN) uint8_t
	msif_dma_buf[MSIF_TEST_SECTORS * MS_SECTOR_SIZE];

/* Read the first sectors through the FIFO and with DMA, then compare */
static void msif_test_dma(void)
{
	uint32_t start, fifo_us, dma_us;
	bool same;
	int ret;

	start = timer_get_us();
	for (int i = 0; i < MSIF_TEST_SECTORS; i++)
		msif_read_sector(i, &msif_fifo_buf[i * MS_SECTOR_SIZE]);
	fifo_us = timer_get_us() - start;

	start = timer_get_us();
	ret = msif_read_sectors(0, MSIF_TEST_SECTORS, msif_dma_buf);
	dma_us = timer_get_us() - start;

	if (ret) {
		LOG("MS DMA read of %d sectors failed: %d\n", MSIF_TEST_SECTORS,
		    ret);
		return;
	}

	same = !memcmp(msif_fifo_buf, msif_dma_buf, sizeof(msif_dma_buf));

	LOG("MS DMA read of %d sectors %s\n", MSIF_TEST_SECTORS,
	    same ? "matches the FIFO read" : "differs from the FIFO read");
	LOG("FIFO %" PRIu32 " us, DMA %" PRIu32 " us\n", fifo_us, dma_us);
}

static const uint32_t touch_colors[] = {
	RED, GREEN, BLUE, YELLOW, WHITE, CYAN, ORANGE, PINK, LIME, PURPLE,
};

/* Mark every touch of both panels */
static void draw_touch(void)
{
	struct touch_data touch;

	touch_read(TOUCH_PORT_FRONT | TOUCH_PORT_BACK, &touch);

	for (int i = 0; i < touch.num_front; i++) {
		draw_rectangle((touch.front[i].x * 960) / 1920,
			       (touch.front[i].y * 544) / 1088, 6, 6,
			       touch_colors[i % ARRAY_SIZE(touch_colors)]);
	}

	for (int i = 0; i < touch.num_back; i++) {
		draw_rectangle((touch.back[i].x * 960) / 1920,
			       (touch.back[i].y * 544) / 1088, 6, 6,
			       touch_colors[(touch.num_front + i) %
					    ARRAY_SIZE(touch_colors)]);
	}

	font_draw_stringf(670, 10, WHITE, "%02d %03d %04d %04d",
			  touch.front[0].id, touch.front[0].force,
			  touch.front[0].x, touch.front[0].y);
}

/* Show the newest accelerometer and gyroscope values, kept in last */
static void draw_motion(struct motion_sample *last)
{
	struct motion_sample motion[16];
	int motion_num = motion_read(motion, ARRAY_SIZE(motion));

	for (int i = 0; i < motion_num; i++) {
		if (motion[i].flags & MOTION_SAMPLE_ACCEL) {
			memcpy(last->accel, motion[i].accel,
			       sizeof(last->accel));
		}
		if (motion[i].flags & MOTION_SAMPLE_GYRO)
			memcpy(last->gyro, motion[i].gyro, sizeof(last->gyro));
	}

	font_draw_stringf(50, 240, WHITE, "Accel: %6d %6d %6d", last->accel[0],
			  last->accel[1], last->accel[2]);
	font_draw_stringf(50, 260, WHITE, "Gyro:  %6d %6d %6d", last->gyro[0],
			  last->gyro[1], last->gyro[2]);
}

int main(struct kbl_param *kbl_param, uint32_t cpu_id)
{
	unsigned int frame = 0;

	if (cpu_id != 0)
		while (1)
			wfe();

	sysroot_init(kbl_param);

	pervasive_gpio_clock_enable();
	pervasive_gpio_reset_disable();
	pervasive_uart_clock_enable(0);
	pervasive_uart_reset_disable(0);
	pervasive_i2c_clock_enable(1);
	pervasive_i2c_reset_disable(1);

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
	display_set_framebuffer(CDRAM_BASE, 0);

	bool msif_powered = false;

	if (pervasive_removable_memory_get_card_insert_state() &&
	    (msif_key[0] != 0)) {
		msif_init();
		syscon_msif_set_power(true);
		msif_powered = true;
		int msif_ret = msif_setup(msif_key);

		uint8_t sector[MS_SECTOR_SIZE];
		if (msif_ret == MSIF_OK)
			msif_ret = msif_read_sector(0, sector);

		if (msif_ret == MSIF_OK) {
			LOG("MS auth done!\n");
			LOG_BUFFER("MBR:", sector, MS_SECTOR_SIZE);
			msif_test_dma();
		} else {
			LOG("MS setup or first read failed: %d\n", msif_ret);
		}
	}

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

	ctrl_set_analog_sampling(true);

	/* The PSTV has no touch panels and no motion sensor */
	bool handheld = !sysroot_model_is_dolce();
	struct motion_info motion_info = {};
	struct motion_sample motion_last = {};
	int motion_ret = -1;

	if (handheld) {
		touch_init();
		touch_configure(TOUCH_PORT_FRONT | TOUCH_PORT_BACK,
				TOUCH_MAX_REPORT_FRONT, TOUCH_MAX_REPORT_BACK);
		touch_set_force_level(TOUCH_PORT_FRONT | TOUCH_PORT_BACK, 0xFF,
				      0xFF);

		motion_ret = motion_init();
		if (motion_ret == 0)
			motion_ret = motion_start();
		motion_get_info(&motion_info);
		LOG("Motion init: %d\n", motion_ret);
	}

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
			  pervasive_removable_memory_get_card_insert_state());

	font_draw_stringf(50, 200, WHITE, "Syscon hardware info: 0x%08" PRIX32,
			  syscon_get_hardware_info());

	if (handheld) {
		font_draw_stringf(
			50, 220, WHITE, "Motion: %s, init %d, firmware 0x%04X",
			motion_info.direct ? "ICM-20608" : "microcontroller",
			motion_ret, motion_info.firmware_version);
	} else {
		font_draw_string(50, 220, WHITE,
				 "No touch or motion on the PSTV");
	}

	while (1) {
		struct ctrl_data ctrl;
		ctrl_read(&ctrl);

		draw_rectangle(960 / 2 + ctrl.lx - 128,
			       544 / 2 + ctrl.ly - 128 - 4, 8, 8, ORANGE);
		draw_rectangle(960 / 2 + ctrl.rx - 128,
			       544 / 2 + ctrl.ry - 128 - 4, 8, 8, CYAN);

		if (handheld) {
			draw_touch();
			draw_motion(&motion_last);
		}

		if (CTRL_BUTTON_HELD(ctrl.buttons, CTRL_POWER))
			break;

		if (frame++ % 10 < 5)
			gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);
		else
			gpio_port_clear(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

		/* Add some delay between iterations, otherwise no touch data is reported */
		mdelay(16);
	}

	if (handheld) {
		motion_stop();
		motion_fini();
	}

	/*
	 * Power the memory card down, so that the system software finds it
	 * unauthenticated after the reset
	 */
	if (msif_powered)
		syscon_msif_set_power(false);

	syscon_reset_device(SYSCON_RESET_TYPE_COLD_RESET, 0);

	return 0;
}
