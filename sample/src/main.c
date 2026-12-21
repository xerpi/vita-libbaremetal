/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdarg.h>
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
#include <baremetal/sdif.h>
#include <baremetal/part.h>
#include <baremetal/fat.h>
#include <baremetal/draw.h>
#include <baremetal/font.h>
#include <baremetal/timer.h>
#include <baremetal/utils.h>
#include <baremetal/hdmi.h>
#include <baremetal/cec.h>
#include <baremetal/uart.h>
#include "sample_log.h"

static const uint8_t msif_key[32] = {
	0xD4, 0x19, 0xA2, 0xEB, 0x9D, 0x61, 0xA5, 0x2F, 0x4F, 0xA2, 0x8B,
	0x27, 0xE3, 0x2F, 0xCD, 0xD7, 0xE0, 0x04, 0x8D, 0x44, 0x3D, 0x63,
	0xC9, 0x2C, 0x0B, 0x27, 0x13, 0x55, 0x41, 0xD9, 0x2E, 0xC4,
};

#define MSIF_TEST_SECTORS   64
/* The UART the log goes out on, and the line on it that exits */
#define SAMPLE_LOG_UART_BUS 0
#define SAMPLE_UART_EXIT    "exit"
/* Followed by the Unix time in seconds, sets the clock */
#define SAMPLE_UART_TIME    "time "
/* One pass of the main loop */
#define SAMPLE_FRAME_US	    16000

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

/* What list_partitions() found, for the screen */
struct parts_result {
	int ret;
	enum part_format format;
	uint8_t count;
};

/* The longest file system description in the log */
#define SAMPLE_FS_TEXT_SIZE    80
/* Most root directory entries logged for a volume */
#define SAMPLE_DIR_MAX_ENTRIES 16
/* The FatFs drive the volumes are mounted on, one at a time */
#define SAMPLE_FAT_DRIVE       0
#define SAMPLE_FAT_PATH	       "0:"

/* The first sectors of a device or partition, aligned for either DMA */
static alignas(MSIF_DMA_ALIGN)
	uint8_t part_buf[PART_FS_PROBE_SECTORS * PART_SECTOR_SIZE];

static const char *part_format_name(enum part_format format)
{
	switch (format) {
	case PART_FORMAT_SCE:
		return "SCE";
	case PART_FORMAT_DOS:
		return "DOS";
	default:
		return "none";
	}
}

/* Probe the file system at sector of a device, and describe it for the log */
static int describe_fs(const struct fat_disk *device, uint32_t sector,
		       struct part_fs_info *fs, char *text, size_t size)
{
	int ret = device->read(device->ctx, sector, PART_FS_PROBE_SECTORS,
			       part_buf);

	if (ret) {
		memset(fs, 0, sizeof(*fs));
		snprintf(text, size, "read failed: %d", ret);
		return ret;
	}

	ret = part_probe_fs(part_buf, fs);
	if (ret) {
		snprintf(text, size, "no file system");
	} else {
		snprintf(text, size,
			 "%s %" PRIu32 " MiB, %" PRIu32 " byte clusters%s%s",
			 part_fs_name(fs->fs), fs->sectors / 2048,
			 fs->cluster_size, fs->label[0] ? ", label " : "",
			 fs->label);
	}
	return ret;
}

/*
 * Mount a FAT or exFAT volume with FatFs, and log its label, its free space
 * and the start of its root directory
 */
static void list_volume(const struct fat_disk *disk)
{
	FATFS fatfs;
	FATFS *mounted;
	DIR dir;
	FILINFO info;
	char label[64];
	DWORD serial, free_clusters;
	FRESULT res;

	fat_attach(SAMPLE_FAT_DRIVE, disk);
	res = f_mount(&fatfs, SAMPLE_FAT_PATH, 1);
	if (res) {
		LOG("    mount failed: %d\n", res);
		fat_detach(SAMPLE_FAT_DRIVE);
		return;
	}

	if (f_getlabel(SAMPLE_FAT_PATH, label, &serial))
		label[0] = '\0';
	res = f_getfree(SAMPLE_FAT_PATH, &free_clusters, &mounted);
	if (res) {
		LOG("    label '%s', serial %08" PRIX32 ", free space: %d\n",
		    label, serial, res);
	} else {
		LOG("    label '%s', serial %08" PRIX32 ", %" PRIu32
		    " of %" PRIu32 " MiB free\n",
		    label, serial, free_clusters * mounted->csize / 2048,
		    (mounted->n_fatent - 2) * mounted->csize / 2048);
	}

	res = f_opendir(&dir, SAMPLE_FAT_PATH "/");
	if (res) {
		LOG("    root directory: %d\n", res);
	} else {
		uint32_t entries = 0;

		while (!f_readdir(&dir, &info) && info.fname[0]) {
			if (entries++ >= SAMPLE_DIR_MAX_ENTRIES)
				continue;
			if (info.fattrib & AM_DIR) {
				LOG("    %-10s %s/\n", "dir", info.fname);
			} else {
				LOG("    %10llu %s\n",
				    (unsigned long long)info.fsize, info.fname);
			}
		}
		if (entries > SAMPLE_DIR_MAX_ENTRIES) {
			LOG("    and %" PRIu32 " more\n",
			    entries - SAMPLE_DIR_MAX_ENTRIES);
		}
		f_closedir(&dir);
	}

	f_unmount(SAMPLE_FAT_PATH);
	fat_detach(SAMPLE_FAT_DRIVE);
}

static bool fs_is_fat(enum part_fs fs)
{
	return fs == PART_FS_FAT12 || fs == PART_FS_FAT16 ||
	       fs == PART_FS_FAT32 || fs == PART_FS_EXFAT;
}

/*
 * Read the partition table of a device and log every entry with the file
 * system it holds, and what FatFs finds on the FAT and exFAT ones. Without a
 * table, do the same for a volume from sector 0. The sample only reads, so
 * its disks have no write function.
 */
static struct parts_result list_partitions(const char *name,
					   const struct fat_disk *device)
{
	struct parts_result res = {};
	struct part_table table;
	struct part_fs_info fs;
	char text[SAMPLE_FS_TEXT_SIZE];

	res.ret = device->read(device->ctx, 0, 1, part_buf);
	if (res.ret) {
		LOG("%s partitions: reading sector 0 failed: %d\n", name,
		    res.ret);
		return res;
	}

	if (part_read_table(part_buf, &table)) {
		describe_fs(device, 0, &fs, text, sizeof(text));
		LOG("%s partitions: no table, sector 0 holds %s\n", name, text);
		if (fs_is_fat(fs.fs))
			list_volume(device);
		return res;
	}

	res.format = table.format;
	res.count = table.count;
	LOG("%s partitions: %s table, %u entries", name,
	    part_format_name(table.format), table.count);
	if (table.format == PART_FORMAT_SCE)
		LOG(", device of %" PRIu32 " sectors", table.sectors);
	LOG("\n");

	for (uint8_t i = 0; i < table.count; i++) {
		const struct part_entry *e = &table.entries[i];

		describe_fs(device, e->start, &fs, text, sizeof(text));
		LOG("  %-7s %-8s start %8" PRIu32 " sectors %8" PRIu32
		    " (%5" PRIu32 " MiB) flags 0x%02X acl 0x%03X: %s\n",
		    table.format == PART_FORMAT_SCE ? part_code_name(e->code)
						    : "-",
		    part_type_name(e->type), e->start, e->sectors,
		    e->sectors / 2048, e->flags, e->acl, text);

		if (fs_is_fat(fs.fs)) {
			struct fat_disk volume = *device;

			volume.start = e->start;
			volume.sectors = e->sectors;
			list_volume(&volume);
		}
	}

	return res;
}

/* A read only disk over the whole card of an SDIF host */
static struct fat_disk sdif_device_disk(const struct sdif_device *dev)
{
	struct fat_disk disk;

	fat_disk_sdif(&disk, dev, 0, dev->sectors);
	disk.write = nullptr;
	return disk;
}

/* A device's table on the screen: its format and entry count */
static void format_parts(char *text, size_t size,
			 const struct parts_result *parts, bool present)
{
	if (!present) {
		snprintf(text, size, "-");
	} else if (parts->ret) {
		snprintf(text, size, "error %d", parts->ret);
	} else if (parts->format == PART_FORMAT_NONE) {
		snprintf(text, size, "none");
	} else {
		snprintf(text, size, "%s %u", part_format_name(parts->format),
			 parts->count);
	}
}

#define EMMC_TEST_SECTORS 64

/* ADMA2 descriptors for the eMMC, 32 move up to 4096 sectors per command */
static alignas(SDHCI_ADMA2_ALIGN) struct sdhci_adma2_desc emmc_dma_desc[32];

static alignas(SDHCI_ADMA2_ALIGN) uint8_t
	emmc_fifo_buf[EMMC_TEST_SECTORS * SDIF_SECTOR_SIZE];
static alignas(SDHCI_ADMA2_ALIGN) uint8_t
	emmc_dma_buf[EMMC_TEST_SECTORS * SDIF_SECTOR_SIZE];

/* What emmc_test() found, for the screen */
struct emmc_result {
	int ret;
	uint32_t sectors;
	uint32_t clock_hz;
	uint8_t bus_width;
	bool same;
	struct parts_result parts;
};

/*
 * Set up the eMMC, give it the ADMA2 descriptors and read its first sector.
 * Then read the first sectors through the FIFO and by DMA, and compare.
 */
static struct emmc_result emmc_test(void)
{
	struct emmc_result res = {};
	struct sdif_device emmc;
	uint8_t sector[SDIF_SECTOR_SIZE];

	res.ret = sdif_init(&emmc, SDIF_HOST_EMMC);
	if (!res.ret) {
		res.ret = sdif_set_dma_descriptors(&emmc, emmc_dma_desc,
						   ARRAY_SIZE(emmc_dma_desc));
	}
	if (!res.ret)
		res.ret = sdif_read_sectors(&emmc, 0, 1, sector);
	if (res.ret) {
		LOG("eMMC setup or first read failed: %d\n", res.ret);
		return res;
	}

	res.sectors = emmc.sectors;
	res.clock_hz = emmc.clock_hz;
	res.bus_width = emmc.bus_width;
	LOG("eMMC: %" PRIu32 " sectors, %" PRIu32 " Hz %u bit bus\n",
	    emmc.sectors, emmc.clock_hz, emmc.bus_width);
	LOG_BUFFER("eMMC sector 0:", sector, SDIF_SECTOR_SIZE);

	sdif_set_dma(&emmc, false);
	uint32_t start = timer_get_us();
	const int fifo_ret =
		sdif_read_sectors(&emmc, 0, EMMC_TEST_SECTORS, emmc_fifo_buf);
	const uint32_t fifo_us = timer_get_us() - start;

	sdif_set_dma(&emmc, true);
	start = timer_get_us();
	const int dma_ret =
		sdif_read_sectors(&emmc, 0, EMMC_TEST_SECTORS, emmc_dma_buf);
	const uint32_t dma_us = timer_get_us() - start;

	res.ret = fifo_ret ? fifo_ret : dma_ret;
	if (res.ret) {
		LOG("eMMC read of %d sectors failed: %d\n", EMMC_TEST_SECTORS,
		    res.ret);
		return res;
	}

	res.same = !memcmp(emmc_fifo_buf, emmc_dma_buf, sizeof(emmc_dma_buf));
	LOG("eMMC DMA read of %d sectors %s\n", EMMC_TEST_SECTORS,
	    res.same ? "matches the FIFO read" : "differs from the FIFO read");
	LOG("FIFO %" PRIu32 " us, DMA %" PRIu32 " us\n", fifo_us, dma_us);

	const struct fat_disk disk = sdif_device_disk(&emmc);

	res.parts = list_partitions("eMMC", &disk);

	return res;
}

/* What sdif_init() found on a host with a removable or SDIO card */
struct card_result {
	int ret;
	bool inserted;
	struct sdif_device dev;
	struct parts_result parts;
};

/*
 * Bring up the card in the game card slot and list its partitions. Game
 * cards are MMC, and their data needs an authentication this sample does not
 * do, so their reads fail. An SD card in an adapter reads like any other.
 */
static struct card_result gc_test(void)
{
	struct card_result res = {};

	res.ret = sdif_init(&res.dev, SDIF_HOST_GC);
	res.inserted = sdif_is_card_inserted(SDIF_HOST_GC);
	if (!res.inserted) {
		LOG("Game card: none\n");
	} else if (res.ret) {
		LOG("Game card init failed: %d\n", res.ret);
	} else {
		LOG("Game card: %s, %" PRIu32 " sectors, %" PRIu32
		    " Hz %u bit bus\n",
		    res.dev.version ? "SD" : "MMC", res.dev.sectors,
		    res.dev.clock_hz, res.dev.bus_width);
		const struct fat_disk disk = sdif_device_disk(&res.dev);

		res.parts = list_partitions("Game card", &disk);
	}

	return res;
}

/* Power up the WLAN/BT chip and identify it, an SDIO card */
static struct card_result wlan_test(void)
{
	struct card_result res = {};

	res.ret = sdif_init(&res.dev, SDIF_HOST_WLAN_BT);
	res.inserted = sdif_is_card_inserted(SDIF_HOST_WLAN_BT);
	if (res.ret) {
		LOG("WLAN/BT init failed: %d\n", res.ret);
		return res;
	}

	LOG("WLAN/BT: vendor 0x%04X card 0x%04X, %u functions, %" PRIu32
	    " Hz %u bit bus\n",
	    res.dev.vendor, res.dev.device, res.dev.functions, res.dev.clock_hz,
	    res.dev.bus_width);

	return res;
}

#define GREY	    RGBA8(80, 80, 80, 255)
#define LABEL_COLOR RGBA8(150, 150, 150, 255)

/*
 * The text lines: what the console is and found at the top, the live
 * readings under a rule
 */
enum sample_line {
	LINE_TITLE,
	LINE_MODEL,
	LINE_BOARD,
	LINE_EMMC,
	LINE_CARDS,
	LINE_PARTS,
	LINE_WLAN,
	LINE_SENSOR, /* The motion sensor, or CEC on the PSTV */
	LINE_RULE,
	LINE_CLOCK,
	LINE_BUTTONS,
	LINE_BUTTONS_MORE,
	LINE_STICKS,
	LINE_ACCEL,
	LINE_TOUCH,
	LINE_USB,
	LINE_USB_STATS,
	LINE_USB_INPUT,
	TEXT_LINES,
	/*
	 * The PSTV has no sticks, motion sensor or touch, but remote keys.
	 * Its syscon still answers the stick read with centered values.
	 */
	LINE_REMOTE = LINE_STICKS,
	LINE_REMOTE_LAST = LINE_ACCEL,
};

/* Screen layout, in pixels, sized for the 960x544 panel */
#define LINE(n)	     (8 + (n) * 20)
#define TEXT_X	     8
/* A grey label, then the value from this column */
#define LABEL_COLS   8
#define VALUE_X	     (TEXT_X + LABEL_COLS * 16)
#define BOX_Y	     LINE(TEXT_LINES + 1)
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
/*
 * The readings that reach the box edges: 1 g at the 4 g full scale, and
 * about 250 degrees per second at the 2000 full scale
 */
#define ACCEL_EDGE   8192
#define GYRO_EDGE    4096

#define CEC_HISTORY 4
#define TEXT_COLS   64
#define DOT	    4
#define BALL	    8

#define HDMI_MARGIN_X 40
#define HDMI_MARGIN_Y 32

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

/* A dot drawn last frame, to erase it */
struct dot {
	int x;
	int y;
	bool shown;
};

/* The live state, kept between frames */
struct sample_state {
	/*
	 * What each text line shows. The framebuffer is uncached, so only the
	 * characters that change get drawn.
	 */
	char text[TEXT_LINES][TEXT_COLS];
	struct dot sticks[2];
	struct dot touches[TOUCH_MAX_REPORT_FRONT + TOUCH_MAX_REPORT_BACK];
	uint32_t old_buttons;
	struct motion_sample motion_last;
	/* The ball and the turn dot, then their z markers */
	struct dot tilt;
	struct dot tilt_z;
	struct dot turn;
	struct dot turn_z;
	bool cec_on;
	bool cec_held;
	uint8_t cec_key;
	uint8_t cec_history[CEC_HISTORY];
	int cec_keys;
	/* The line coming in on the UART, cut at its size */
	char uart_line[24];
	size_t uart_len;
};

static void draw_frame(int x, int y, int w, int h, uint32_t color)
{
	draw_rectangle(x - 1, y - 1, w + 2, 1, color);
	draw_rectangle(x - 1, y + h, w + 2, 1, color);
	draw_rectangle(x - 1, y, 1, h, color);
	draw_rectangle(x + w, y, 1, h, color);
}

static void draw_label_at(int x, int y, const char *label)
{
	font_draw_string(x, y, LABEL_COLOR, label);
}

static void draw_label(int line, const char *label)
{
	draw_label_at(TEXT_X, LINE(line), label);
}

/* A line of the fixed info at the top, its label and its value */
[[gnu::format(printf, 3, 4)]] static void draw_info(int line, const char *label,
						    const char *fmt, ...)
{
	char buf[TEXT_COLS];
	va_list args;

	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);

	draw_label(line, label);
	font_draw_string(VALUE_X, LINE(line), WHITE, buf);
}

/*
 * Print the value of a live line, after its label. Only the characters that
 * changed get drawn.
 */
[[gnu::format(printf, 3, 4)]] static void draw_text(struct sample_state *st,
						    int line, const char *fmt,
						    ...)
{
	char *old = st->text[line];
	char buf[TEXT_COLS];
	int len, old_len;
	va_list args;

	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);

	len = strlen(buf);
	old_len = strlen(old);
	for (int i = 0; i < len || i < old_len; i++) {
		const char c = i < len ? buf[i] : ' ';

		if (c != (i < old_len ? old[i] : ' '))
			font_draw_char(VALUE_X + i * 16, LINE(line), WHITE, c);
	}
	memcpy(old, buf, len + 1);
}

/* Move a dot: erase it where it was and draw it where it is */
static void draw_dot(struct dot *dot, int x, int y, int size, bool shown,
		     uint32_t color)
{
	if (dot->shown && (!shown || dot->x != x || dot->y != y))
		draw_rectangle(dot->x, dot->y, size, size, BLACK);
	if (shown)
		draw_rectangle(x, y, size, size, color);
	dot->x = x;
	dot->y = y;
	dot->shown = shown;
}

/* The held buttons by name, on two lines, and the new presses in the log */
static void draw_buttons(struct sample_state *st, uint32_t buttons)
{
	char line[2][64] = { "", "" };
	int len[2] = { 0, 0 };

	for (int i = 0; i < ARRAY_SIZE(button_names); i++) {
		int l;

		if (CTRL_BUTTON_PRESSED(buttons, st->old_buttons,
					button_names[i].mask)) {
			LOG("Button %s\n", button_names[i].name);
		}
		if (!CTRL_BUTTON_HELD(buttons, button_names[i].mask))
			continue;

		l = len[0] + strlen(button_names[i].name) < 48 ? 0 : 1;
		len[l] += snprintf(&line[l][len[l]], sizeof(line[l]) - len[l],
				   "%s ", button_names[i].name);
	}
	st->old_buttons = buttons;

	draw_text(st, LINE_BUTTONS, "%s", line[0]);
	draw_text(st, LINE_BUTTONS_MORE, "%s", line[1]);
}

/* Stick values and a dot in a box for each stick */
static void draw_sticks(struct sample_state *st, const struct ctrl_data *ctrl)
{
	draw_text(st, LINE_STICKS, "left %3u %3u   right %3u %3u", ctrl->lx,
		  ctrl->ly, ctrl->rx, ctrl->ry);

	draw_dot(&st->sticks[0], STICK_L_X + ctrl->lx / 4, BOX_Y + ctrl->ly / 4,
		 DOT, true, ORANGE);
	draw_dot(&st->sticks[1], STICK_R_X + ctrl->rx / 4, BOX_Y + ctrl->ry / 4,
		 DOT, true, CYAN);
}

static void draw_touch_points(struct dot *dots, int max, int box_x,
			      const struct touch_report *points, int num,
			      int color_base)
{
	for (int i = 0; i < max; i++) {
		int x = 0, y = 0;

		if (i < num) {
			x = points[i].x / 8;
			y = points[i].y / 8;
			if (x > TOUCH_BOX_W - DOT)
				x = TOUCH_BOX_W - DOT;
			if (y > TOUCH_BOX_H - DOT)
				y = TOUCH_BOX_H - DOT;
		}
		draw_dot(&dots[i], box_x + x, BOX_Y + y, DOT, i < num,
			 touch_colors[(color_base + i) %
				      ARRAY_SIZE(touch_colors)]);
	}
}

/* The touches of both panels, scaled into their boxes */
static void draw_touch(struct sample_state *st)
{
	struct touch_data touch;

	touch_read(TOUCH_PORT_FRONT | TOUCH_PORT_BACK, &touch);

	draw_touch_points(st->touches, TOUCH_MAX_REPORT_FRONT, TOUCH_F_X,
			  touch.front, touch.num_front, 0);
	draw_touch_points(&st->touches[TOUCH_MAX_REPORT_FRONT],
			  TOUCH_MAX_REPORT_BACK, TOUCH_B_X, touch.back,
			  touch.num_back, touch.num_front);

	if (touch.num_front) {
		draw_text(st, LINE_TOUCH,
			  "front %" PRIu32
			  "  id %02d force %03d at %4d %4d   back %" PRIu32,
			  touch.num_front, touch.front[0].id,
			  touch.front[0].force, touch.front[0].x,
			  touch.front[0].y, touch.num_back);
	} else {
		draw_text(st, LINE_TOUCH, "front 0%32s back %" PRIu32, "",
			  touch.num_back);
	}
}

/* Where a reading puts a ball in a box: zero in the middle, edge at the edge */
static int motion_pos(int value, int edge)
{
	const int half = (MOTION_BOX - BALL) / 2;
	int pos = value * half / edge;

	if (pos > half)
		pos = half;
	if (pos < -half)
		pos = -half;
	return half + pos;
}

/*
 * The newest accelerometer and gyroscope values, kept in last. The ball
 * rolls to the lower side, the turn dot moves with the turn rate.
 */
static void draw_motion(struct sample_state *st)
{
	struct motion_sample *last = &st->motion_last;
	struct motion_sample motion[16];
	const int motion_num = motion_read(motion, ARRAY_SIZE(motion));

	for (int i = 0; i < motion_num; i++) {
		if (motion[i].flags & MOTION_SAMPLE_ACCEL) {
			memcpy(last->accel, motion[i].accel,
			       sizeof(last->accel));
		}
		if (motion[i].flags & MOTION_SAMPLE_GYRO)
			memcpy(last->gyro, motion[i].gyro, sizeof(last->gyro));
	}

	draw_text(st, LINE_ACCEL, "%6d %6d %6d  gyro %6d %6d %6d",
		  last->accel[0], last->accel[1], last->accel[2], last->gyro[0],
		  last->gyro[1], last->gyro[2]);

	/* The sensor x axis runs along the screen height, y along its width */
	draw_dot(&st->tilt, TILT_X + motion_pos(last->accel[1], ACCEL_EDGE),
		 BOX_Y + motion_pos(-last->accel[0], ACCEL_EDGE), BALL, true,
		 YELLOW);
	draw_dot(&st->tilt_z, TILT_Z_X,
		 BOX_Y + motion_pos(last->accel[2], ACCEL_EDGE), BALL, true,
		 YELLOW);
	draw_dot(&st->turn, TURN_X + motion_pos(last->gyro[0], GYRO_EDGE),
		 BOX_Y + motion_pos(last->gyro[1], GYRO_EDGE), BALL, true,
		 PINK);
	draw_dot(&st->turn_z, TURN_Z_X,
		 BOX_Y + motion_pos(last->gyro[2], GYRO_EDGE), BALL, true,
		 PINK);
}

/* Remote keys the TV forwards over CEC, the held one and the last ones */
static void draw_cec(struct cec_device *cec, struct sample_state *st)
{
	struct cec_event ev;
	/* As many of the last keys as fit on the line */
	char history[49] = "";
	int len = 0;

	/* A key press and its release come in frames of their own */
	for (int i = 0; i < 4; i++) {
		if (!cec_poll(cec, &ev))
			continue;
		if (ev.type == CEC_EVENT_KEY_PRESSED) {
			LOG("CEC key %s\n", cec_ui_cmd_name(ev.key));
			st->cec_held = true;
			st->cec_key = ev.key;
			for (int k = CEC_HISTORY - 1; k > 0; k--)
				st->cec_history[k] = st->cec_history[k - 1];
			st->cec_history[0] = ev.key;
			if (st->cec_keys < CEC_HISTORY)
				st->cec_keys++;
		} else if (ev.type == CEC_EVENT_KEY_RELEASED) {
			st->cec_held = false;
		} else if (ev.type == CEC_EVENT_STANDBY) {
			LOG("CEC standby from %u\n", ev.from);
		}
	}

	for (int i = 0; i < st->cec_keys; i++) {
		const char *name = cec_ui_cmd_name(st->cec_history[i]);

		if (len + strlen(name) + 2 >= sizeof(history))
			break;
		len += snprintf(&history[len], sizeof(history) - len, "%s  ",
				name);
	}

	draw_text(st, LINE_REMOTE, "%s",
		  st->cec_held ? cec_ui_cmd_name(st->cec_key) : "");
	draw_text(st, LINE_REMOTE_LAST, "%s", history);
}

/* The date and time from the syscon clock, in UTC */
static void draw_clock(struct sample_state *st)
{
	uint64_t time_us;
	uint32_t count;

	if (syscon_rtc_get_time(&time_us) < 0 ||
	    time_us < SYSCON_RTC_UNIX_EPOCH_US ||
	    syscon_rtc_get_count(&count) < 0) {
		draw_text(st, LINE_CLOCK, "not set");
		return;
	}

	struct syscon_rtc_date date;

	syscon_rtc_to_date(time_us, &date);
	draw_text(st, LINE_CLOCK,
		  "%04u-%02u-%02u %02u:%02u:%02u UTC  counter %" PRIu32,
		  date.year, date.month, date.day, date.hour, date.minute,
		  date.second, count);
}

/* Set the clock from a line of SAMPLE_UART_TIME and the Unix time */
static void sample_uart_set_time(const char *digits, size_t len)
{
	uint64_t secs = 0;

	/* Twelve digits reach far past what the base can hold */
	if (!len || len > 12) {
		LOG("Bad time on the UART line\n");
		return;
	}
	for (size_t i = 0; i < len; i++) {
		if (digits[i] < '0' || digits[i] > '9') {
			LOG("Bad time on the UART line\n");
			return;
		}
		secs = secs * 10 + (digits[i] - '0');
	}

	if (syscon_rtc_set_time(secs * 1000000 + SYSCON_RTC_UNIX_EPOCH_US) < 0)
		LOG("Setting the clock failed\n");
	else
		LOG("Clock set to %llu\n", (unsigned long long)secs);
}

/*
 * A line of SAMPLE_UART_EXIT on the UART exits as holding Power does, for a
 * console nobody is at. A whole line, so that noise on an unconnected RX pin
 * does not exit. A line of SAMPLE_UART_TIME sets the clock.
 */
static bool sample_uart_exit(struct sample_state *st)
{
	const size_t time_len = strlen(SAMPLE_UART_TIME);

	while (uart_read_fifo_data_available(SAMPLE_LOG_UART_BUS)) {
		const char c = uart_read(SAMPLE_LOG_UART_BUS);
		const size_t len = st->uart_len;

		if (c != '\r' && c != '\n') {
			if (st->uart_len < sizeof(st->uart_line))
				st->uart_line[st->uart_len++] = c;
			continue;
		}

		st->uart_len = 0;
		if (len == strlen(SAMPLE_UART_EXIT) &&
		    memcmp(st->uart_line, SAMPLE_UART_EXIT, len) == 0) {
			LOG("Exit line on the UART\n");
			return true;
		}
		if (len >= time_len &&
		    memcmp(st->uart_line, SAMPLE_UART_TIME, time_len) == 0) {
			sample_uart_set_time(&st->uart_line[time_len],
					     len - time_len);
		}
	}
	return false;
}

/* Become the input the TV shows, it then sends its remote keys */
static int sample_start_cec(struct cec_device *cec, struct sample_state *st)
{
	const int ret = cec_init(cec, "PS TV");

	if (ret == 0)
		cec_set_active_source(cec);
	st->cec_on = ret == 0;
	LOG("CEC init: %d, address %u\n", ret, cec->log_addr);
	return ret;
}

/* The CEC line of the fixed info, and the labels of the remote keys */
static void draw_cec_info(const struct cec_device *cec,
			  const struct sample_state *st, int cec_ret)
{
	/* Clear what an earlier state left */
	draw_rectangle(VALUE_X, LINE(LINE_SENSOR), 944 - (VALUE_X - TEXT_X),
		       LINE(1) - LINE(0), BLACK);

	if (st->cec_on) {
		draw_info(LINE_SENSOR, "CEC",
			  "address %u, physical %u.%u.%u.%u", cec->log_addr,
			  cec->phys_addr >> 12, (cec->phys_addr >> 8) & 0xF,
			  (cec->phys_addr >> 4) & 0xF, cec->phys_addr & 0xF);
		draw_label(LINE_REMOTE, "Remote");
		draw_label(LINE_REMOTE_LAST, "Last");
	} else {
		draw_info(LINE_SENSOR, "CEC", "off, %s",
			  cec_ret == -1 && hdmi_get_hpd_state()
				  ? "no free address"
				  : "no TV plugged in");
	}
}

/*
 * Start HDMI again when a TV comes back. It then shows another input, so
 * become the one it shows again. CEC starts with the first TV.
 */
static void sample_follow_hotplug(struct hdmi_hotplug *hotplug,
				  struct cec_device *cec,
				  struct sample_state *st)
{
	switch (hdmi_hotplug_poll(hotplug)) {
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
	draw_cec_info(cec, st, sample_start_cec(cec, st));
}

int main(const struct kbl_param *kbl_param, uint32_t cpu_id)
{
	struct sample_state st = {};
	struct cec_device cec = {};
	struct hdmi_hotplug hotplug;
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

	uart_init(SAMPLE_LOG_UART_BUS, 115200);
	sample_log_init();

	LOG("Baremetal payload started!\n");

	cdram_enable();
	i2c_init_bus(I2C_BUS_1);
	syscon_init();
	sample_log_init_usb();

	if (sysroot_model_is_dolce()) {
		if (display_init(DISPLAY_TYPE_HDMI) < 0)
			LOG("HDMI started without a TV or HDCP\n");
		hdmi_hotplug_init(&hotplug, DSI_VIC_720P60);
	} else if (sysroot_panel_is_lcd()) {
		display_init(DISPLAY_TYPE_LCD);
	} else {
		display_init(DISPLAY_TYPE_OLED);
	}
	display_set_framebuffer(CDRAM_BASE, 0);

	bool msif_powered = false;
	struct parts_result ms_parts = {};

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
			/* The size is not known here, the table has it */
			struct fat_disk disk;

			fat_disk_msif(&disk, 0, UINT32_MAX);
			disk.write = nullptr;
			ms_parts = list_partitions("Memory card", &disk);
		} else {
			ms_parts.ret = msif_ret;
			LOG("MS setup or first read failed: %d\n", msif_ret);
		}
	}

	const struct emmc_result emmc = emmc_test();
	const struct card_result gc = gc_test();
	const struct card_result wlan = wlan_test();

	gpio_set_port_mode(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED,
			   GPIO_PORT_MODE_OUTPUT);
	gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

	ctrl_set_analog_sampling(true);

	/* The PSTV has no touch panels and no motion sensor, but HDMI */
	const bool handheld = !sysroot_model_is_dolce();
	struct motion_info motion_info = {};
	int motion_ret = -1;
	int cec_ret = -1;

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
	} else if (hdmi_get_hpd_state()) {
		cec_ret = sample_start_cec(&cec, &st);
	}

	LOG("Init done!\n");

	draw_fill_screen(BLACK);

	/*
	 * In a larger HDMI framebuffer, keep the layout clear of the edges a
	 * TV crops, about 16 pixels on each side
	 */
	const struct display_config *config = display_get_current_config();
	if (config->width > 960) {
		draw_set_framebuffer(
			config->addr +
			4 * (HDMI_MARGIN_Y * config->pitch + HDMI_MARGIN_X));
	}

	font_draw_string(TEXT_X, LINE(LINE_TITLE), WHITE,
			 "Hello world from baremetal!  Hold Power to exit");
	draw_info(
		LINE_MODEL, "Model", "company 0x%04X product 0x%04X sub 0x%04X",
		kbl_param->pscode.company_code, kbl_param->pscode.product_code,
		kbl_param->pscode.product_sub_code);
	draw_info(LINE_BOARD, "Board",
		  "hw 0x%08" PRIX32 "  syscon 0x%08" PRIX32 "  factory 0x%04X",
		  kbl_param->hardware_info, syscon_get_hardware_info(),
		  kbl_param->pscode.factory_code);

	if (emmc.ret) {
		draw_info(LINE_EMMC, "eMMC", "failed: %d", emmc.ret);
	} else {
		draw_info(
			LINE_EMMC, "eMMC",
			"%" PRIu32 " MiB, %" PRIu32 " MHz %u bit, DMA %s FIFO",
			emmc.sectors / 2048, emmc.clock_hz / 1000000,
			emmc.bus_width, emmc.same ? "matches" : "differs from");
	}

	char game_card[TEXT_COLS];

	if (!gc.inserted) {
		snprintf(game_card, sizeof(game_card), "none");
	} else if (gc.ret) {
		snprintf(game_card, sizeof(game_card), "failed: %d", gc.ret);
	} else {
		snprintf(game_card, sizeof(game_card),
			 "%s %" PRIu32 " MiB, %" PRIu32 " MHz %u bit",
			 gc.dev.version ? "SD" : "MMC", gc.dev.sectors / 2048,
			 gc.dev.clock_hz / 1000000, gc.dev.bus_width);
	}
	draw_info(LINE_CARDS, "Cards", "memory %s, game %s",
		  pervasive_removable_memory_get_card_insert_state() ? "in"
								     : "out",
		  game_card);

	char emmc_parts[TEXT_COLS], ms_text[TEXT_COLS], gc_parts[TEXT_COLS];

	format_parts(emmc_parts, sizeof(emmc_parts), &emmc.parts, !emmc.ret);
	format_parts(ms_text, sizeof(ms_text), &ms_parts, msif_powered);
	format_parts(gc_parts, sizeof(gc_parts), &gc.parts,
		     gc.inserted && !gc.ret);
	draw_info(LINE_PARTS, "Parts", "eMMC %s, memory %s, game %s",
		  emmc_parts, ms_text, gc_parts);

	if (wlan.ret) {
		draw_info(LINE_WLAN, "WLAN/BT", "failed: %d", wlan.ret);
	} else {
		draw_info(LINE_WLAN, "WLAN/BT",
			  "%04X:%04X, %u functions, %" PRIu32 " MHz %u bit",
			  wlan.dev.vendor, wlan.dev.device, wlan.dev.functions,
			  wlan.dev.clock_hz / 1000000, wlan.dev.bus_width);
	}

	if (handheld) {
		draw_info(LINE_SENSOR, "Motion", "%s, init %d, firmware 0x%04X",
			  motion_info.direct ? "ICM-20608" : "MCU", motion_ret,
			  motion_info.firmware_version);
	} else {
		draw_cec_info(&cec, &st, cec_ret);
	}

	draw_rectangle(TEXT_X, LINE(LINE_RULE) + 8, 944, 2, GREY);

	draw_label(LINE_CLOCK, "Clock");
	draw_label(LINE_BUTTONS, "Buttons");
	if (handheld) {
		draw_label(LINE_STICKS, "Sticks");
		draw_label(LINE_ACCEL, "Accel");
		draw_label(LINE_TOUCH, "Touch");
		draw_label(LINE_USB, "USB");
		draw_label(LINE_USB_INPUT, "Input");
	}

	if (handheld) {
		draw_label_at(TOUCH_F_X, BOX_Y - 22, "Front");
		draw_label_at(TOUCH_B_X, BOX_Y - 22, "Back");
		draw_frame(TOUCH_F_X, BOX_Y, TOUCH_BOX_W, TOUCH_BOX_H, GREY);
		draw_frame(TOUCH_B_X, BOX_Y, TOUCH_BOX_W, TOUCH_BOX_H, GREY);

		draw_label_at(TILT_X, BOX_Y - 22, "Tilt");
		draw_label_at(TURN_X, BOX_Y - 22, "Turn");
		draw_frame(TILT_X, BOX_Y, MOTION_BOX, MOTION_BOX, GREY);
		draw_frame(TILT_Z_X, BOX_Y, MOTION_STRIP, MOTION_BOX, GREY);
		draw_frame(TURN_X, BOX_Y, MOTION_BOX, MOTION_BOX, GREY);
		draw_frame(TURN_Z_X, BOX_Y, MOTION_STRIP, MOTION_BOX, GREY);

		draw_label_at(STICK_L_X, BOX_Y - 22, "Sticks");
		draw_frame(STICK_L_X, BOX_Y, STICK_BOX, STICK_BOX, GREY);
		draw_frame(STICK_R_X, BOX_Y, STICK_BOX, STICK_BOX, GREY);
	}

	while (1) {
		struct ctrl_data ctrl;
		ctrl_read(&ctrl);

		/* The clock counts half seconds */
		if (frame % 10 == 0)
			draw_clock(&st);
		draw_buttons(&st, ctrl.buttons);

		if (handheld) {
			draw_sticks(&st, &ctrl);
			draw_motion(&st);
			draw_touch(&st);
		}
		if (!handheld)
			sample_follow_hotplug(&hotplug, &cec, &st);
		if (st.cec_on)
			draw_cec(&cec, &st);
		if (handheld) {
			char usb_stats[TEXT_COLS];

			sample_log_usb_stats(usb_stats, sizeof(usb_stats));
			draw_text(&st, LINE_USB, "serial port %s",
				  sample_log_usb_state());
			draw_text(&st, LINE_USB_STATS, "%s", usb_stats);
			draw_text(&st, LINE_USB_INPUT, "%s",
				  sample_log_usb_input());
		}

		if (CTRL_BUTTON_HELD(ctrl.buttons, CTRL_POWER) ||
		    sample_uart_exit(&st)) {
			break;
		}

		if (frame++ % 10 < 5)
			gpio_port_set(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);
		else
			gpio_port_clear(GPIO_BUS_0, GPIO_PORT_GAMECARD_LED);

		/*
		 * Add some delay between iterations, otherwise no touch data is
		 * reported. Run the USB serial port meanwhile, a host plugged in
		 * gets enumerated and an unplug takes the port off the bus.
		 */
		const uint32_t start = timer_get_us();
		while (timer_get_us() - start < SAMPLE_FRAME_US)
			sample_log_poll();
	}

	LOG("Exiting\n");
	sample_log_stop();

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

	syscon_cold_reset();

	return 0;
}
