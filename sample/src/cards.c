/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <baremetal/msif.h>
#include <baremetal/pervasive.h>
#include <baremetal/syscon.h>
#include <baremetal/timer.h>
#include <baremetal/utils.h>
#include "cards.h"
#include "sample_log.h"
#include "screen.h"

/* Sectors read through the FIFO and by DMA to compare the two */
#define MSIF_TEST_SECTORS 64
#define EMMC_TEST_SECTORS 64

static alignas(MSIF_DMA_ALIGN) uint8_t
	msif_fifo_buf[MSIF_TEST_SECTORS * MSIF_SECTOR_SIZE];
static alignas(MSIF_DMA_ALIGN) uint8_t
	msif_dma_buf[MSIF_TEST_SECTORS * MSIF_SECTOR_SIZE];

/* DMA descriptors for the memory card, 16 move up to 4096 sectors */
static alignas(MSIF_DMA_ALIGN) struct msif_dma_desc msif_dma_desc[16];

/* ADMA2 descriptors for the eMMC, 32 move up to 4096 sectors per command */
static alignas(SDHCI_ADMA2_ALIGN) struct sdhci_adma2_desc emmc_dma_desc[32];

/* And for the game card */
static alignas(SDHCI_ADMA2_ALIGN) struct sdhci_adma2_desc gc_dma_desc[32];

static alignas(SDHCI_ADMA2_ALIGN) uint8_t
	emmc_fifo_buf[EMMC_TEST_SECTORS * SDIF_SECTOR_SIZE];
static alignas(SDHCI_ADMA2_ALIGN) uint8_t
	emmc_dma_buf[EMMC_TEST_SECTORS * SDIF_SECTOR_SIZE];

/* What a card brought up by sdif_init() says about itself */
static void cards_log_registers(const char *name, const struct sdif_device *dev)
{
	struct sdif_cid cid;

	sdif_get_cid(dev, &cid);
	LOG("%s CID: manufacturer 0x%02X, OEM 0x%04X, name '%s', revision "
	    "%u.%u, serial 0x%08" PRIX32 ", made %u-%02u\n",
	    name, cid.manufacturer, cid.oem, cid.name, cid.revision >> 4,
	    cid.revision & 0xF, cid.serial, cid.year, cid.month);
	LOG("%s registers: OCR 0x%08" PRIX32 ", CID %08" PRIX32 "%08" PRIX32
	    "%08" PRIX32 "%08" PRIX32 ", CSD %08" PRIX32 "%08" PRIX32
	    "%08" PRIX32 "%08" PRIX32 "\n",
	    name, dev->ocr, dev->cid[0], dev->cid[1], dev->cid[2], dev->cid[3],
	    dev->csd[0], dev->csd[1], dev->csd[2], dev->csd[3]);
	if (dev->version & SD_VERSION_SD) {
		LOG("%s: SD %" PRIu32 ".%02" PRIu32 ", SCR", name,
		    (dev->version >> 16) & 0xFF, (dev->version >> 8) & 0xFF);
		for (int i = 0; i < SD_SCR_SIZE; i++)
			LOG(" %02X", dev->scr[i]);
		LOG("\n");
	} else {
		LOG("%s: MMC, EXT_CSD_REV %u, card type 0x%02X\n", name,
		    dev->ext_csd_rev, dev->card_type);
	}
}

/* Read the first sectors through the FIFO and with DMA, then compare */
static void msif_test_dma(const struct msif_device *dev)
{
	uint32_t start, fifo_us, dma_us;
	bool same;
	int ret;

	start = timer_get_us();
	for (int i = 0; i < MSIF_TEST_SECTORS; i++) {
		ret = msif_read_sector(i, &msif_fifo_buf[i * MSIF_SECTOR_SIZE]);
		if (ret) {
			LOG("MS FIFO read of sector %d failed: %d\n", i, ret);
			return;
		}
	}
	fifo_us = timer_get_us() - start;

	start = timer_get_us();
	ret = msif_read_sectors(dev, 0, MSIF_TEST_SECTORS, msif_dma_buf);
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

static void ms_power_off(const struct ms_result *ms)
{
	if (ms->powered && syscon_msif_set_power(false) < 0)
		LOG("MS power off failed\n");
}

/*
 * Authenticate an inserted memory card, read its first sector, compare the
 * FIFO and DMA reads and list its partitions
 */
static struct ms_result ms_test(void)
{
	struct ms_result res = {};
	struct msif_device ms;
	uint8_t sector[MSIF_SECTOR_SIZE];
	int ret;

	if (!pervasive_msif_card_inserted())
		return res;

	msif_init(&ms);
	/* msif_setup() turns it on */
	res.powered = true;

	ret = msif_set_dma_descriptors(&ms, msif_dma_desc,
				       ARRAY_SIZE(msif_dma_desc));
	if (ret == MSIF_OK)
		ret = msif_setup();
	if (ret == MSIF_OK)
		ret = msif_read_sector(0, sector);
	if (ret != MSIF_OK) {
		res.parts.ret = ret;
		LOG("MS setup or first read failed: %d\n", ret);
		return res;
	}

	LOG("MS auth done!\n");
	LOG_BUFFER("MBR:", sector, MSIF_SECTOR_SIZE);
	msif_test_dma(&ms);

	struct msif_info info;

	ret = msif_get_info(&info);
	res.sectors = info.sectors;
	if (ret == MSIF_OK) {
		LOG("MS: %" PRIu32 " sectors, %s\n", info.sectors,
		    info.write_protected ? "write protected" : "writable");
	} else {
		LOG("MS capacity read failed: %d\n", ret);
	}

	struct fat_disk disk;

	fat_disk_msif(&disk, &ms, 0, res.sectors ? res.sectors : UINT32_MAX);
	disk.write = nullptr;
	res.parts = volumes_list("Memory card", &disk);

	return res;
}

/*
 * Set up the eMMC, give it the ADMA2 descriptors and read its first sector.
 * Then read the first sectors through the FIFO and by DMA, compare, and list
 * its partitions.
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
	cards_log_registers("eMMC", &emmc);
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

	const struct fat_disk disk = volumes_sdif_disk(&emmc);

	res.parts = volumes_list("eMMC", &disk);

	return res;
}

/*
 * Bring up the card in the game card slot, give it the ADMA2 descriptors and
 * list its partitions. Game cards are MMC, and their data needs an
 * authentication this sample does not do, so their reads fail. An SD card in
 * an adapter reads like any other.
 */
static struct card_result gc_test(void)
{
	struct card_result res = {};

	res.ret = sdif_init(&res.dev, SDIF_HOST_GC);
	if (!res.ret) {
		res.ret = sdif_set_dma_descriptors(&res.dev, gc_dma_desc,
						   ARRAY_SIZE(gc_dma_desc));
	}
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
		cards_log_registers("Game card", &res.dev);
		const struct fat_disk disk = volumes_sdif_disk(&res.dev);

		res.parts = volumes_list("Game card", &disk);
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

void cards_probe(struct cards *cards)
{
	cards->ms = ms_test();
	cards->emmc = emmc_test();
	cards->gc = gc_test();
	cards->wlan = wlan_test();
	msif_detect_init(&cards->ms_detect);
	sdif_detect_init(&cards->gc_detect, SDIF_HOST_GC);
}

void cards_draw_info(const struct screen *screen, const struct cards *cards)
{
	const struct emmc_result *emmc = &cards->emmc;
	const struct card_result *gc = &cards->gc;
	const struct card_result *wlan = &cards->wlan;

	if (emmc->ret) {
		screen_info(screen, LINE_EMMC, "eMMC", "failed: %d", emmc->ret);
	} else {
		screen_info(screen, LINE_EMMC, "eMMC",
			    "%" PRIu32 " MiB, %" PRIu32
			    " MHz %u bit, DMA %s FIFO",
			    emmc->sectors / SECTORS_PER_MIB,
			    emmc->clock_hz / HZ_PER_MHZ, emmc->bus_width,
			    emmc->same ? "matches" : "differs from");
	}

	char game_card[VALUE_COLS + 1];

	if (!gc->inserted) {
		snprintf(game_card, sizeof(game_card), "none");
	} else if (gc->ret) {
		snprintf(game_card, sizeof(game_card), "failed: %d", gc->ret);
	} else {
		snprintf(game_card, sizeof(game_card),
			 "%s %" PRIu32 " MiB, %" PRIu32 " MHz %u bit",
			 gc->dev.version ? "SD" : "MMC",
			 gc->dev.sectors / SECTORS_PER_MIB,
			 gc->dev.clock_hz / HZ_PER_MHZ, gc->dev.bus_width);
	}

	char memory_card[VALUE_COLS + 1];

	if (cards->ms_detect.state != MSIF_CARD_INSERTED) {
		snprintf(memory_card, sizeof(memory_card), "none");
	} else if (!cards->ms.sectors) {
		snprintf(memory_card, sizeof(memory_card), "in");
	} else {
		snprintf(memory_card, sizeof(memory_card), "%" PRIu32 " MiB",
			 cards->ms.sectors / SECTORS_PER_MIB);
	}
	screen_info(screen, LINE_CARDS, "Cards", "memory %s, game %s",
		    memory_card, game_card);

	char emmc_parts[VALUE_COLS + 1], ms_parts[VALUE_COLS + 1],
		gc_parts[VALUE_COLS + 1];

	volumes_format(emmc_parts, sizeof(emmc_parts), &emmc->parts,
		       !emmc->ret);
	volumes_format(ms_parts, sizeof(ms_parts), &cards->ms.parts,
		       cards->ms.powered);
	volumes_format(gc_parts, sizeof(gc_parts), &gc->parts,
		       gc->inserted && !gc->ret);
	screen_info(screen, LINE_PARTS, "Parts", "eMMC %s, memory %s, game %s",
		    emmc_parts, ms_parts, gc_parts);

	if (wlan->ret) {
		screen_info(screen, LINE_WLAN, "WLAN/BT", "failed: %d",
			    wlan->ret);
	} else {
		screen_info(
			screen, LINE_WLAN, "WLAN/BT",
			"%04X:%04X, %u functions, %" PRIu32 " MHz %u bit",
			wlan->dev.vendor, wlan->dev.device, wlan->dev.functions,
			wlan->dev.clock_hz / HZ_PER_MHZ, wlan->dev.bus_width);
	}
}

/* Bring a memory card up when it came, or power it down when it went */
static bool cards_poll_ms(struct cards *cards)
{
	const enum msif_detect_state last = cards->ms_detect.state;
	enum msif_detect_state state;

	msif_detect_poll(&cards->ms_detect);
	state = cards->ms_detect.state;

	if (state == last)
		return false;
	if (state == MSIF_CARD_INSERTED) {
		LOG("Memory card inserted\n");
		cards->ms = ms_test();
	} else if (last == MSIF_CARD_INSERTED) {
		LOG("Memory card removed\n");
		ms_power_off(&cards->ms);
		cards->ms = (struct ms_result){};
	}

	return state != MSIF_CARD_DEBOUNCE;
}

/* The same for the game card slot */
static bool cards_poll_gc(struct cards *cards)
{
	const enum sdif_detect_state last = cards->gc_detect.state;
	enum sdif_detect_state state;

	sdif_detect_poll(&cards->gc_detect);
	state = cards->gc_detect.state;

	if (state == last)
		return false;
	if (state == SDIF_CARD_INSERTED) {
		LOG("Game card inserted\n");
		cards->gc = gc_test();
	} else if (last == SDIF_CARD_INSERTED) {
		LOG("Game card removed\n");
		sdif_power_off(SDIF_HOST_GC);
		cards->gc = (struct card_result){};
	}

	return state != SDIF_CARD_DEBOUNCE;
}

void cards_poll(const struct screen *screen, struct cards *cards)
{
	const bool ms = cards_poll_ms(cards);
	const bool gc = cards_poll_gc(cards);

	if (!ms && !gc)
		return;

	for (int line = LINE_EMMC; line <= LINE_WLAN; line++)
		screen_clear_info(screen, line);
	cards_draw_info(screen, cards);
}

void cards_fini(const struct cards *cards)
{
	ms_power_off(&cards->ms);
}
