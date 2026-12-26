/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "sdif.h"
#include "board.h"
#include "pervasive.h"
#include "timer.h"
#include "utils.h"
#include "smc.h"

#define SDIF_EMMC_BASE	   ((void *)0xE0B00000)
#define SDIF_GC_BASE	   ((void *)0xE0C00000)
#define SDIF_WLAN_BT_BASE  ((void *)0xE0C10000)
#define SDIF_MICRO_SD_BASE ((void *)0xE0C20000)

/* Check pattern echoed back by SD_CMD_SEND_IF_COND */
#define SDIF_IF_COND_CHECK 0xAA

/* Divider of the 48 MHz base clock while the card powers up, 187.5 kHz */
#define SDIF_CLOCK_DIV_POWER_UP	     128
/* And while an MMC is identified, 375 kHz */
#define SDIF_CLOCK_DIV_IDENTIFY	     64
/*
 * The hosts can also run from 47.57 MHz, see PERVASIVE_BASECLK_REG_SDIF_SPI. The
 * library leaves that off.
 */
#define SDIF_BASE_CLOCK_HZ	     48000000
/* How long the internal clock may take to settle, as in Linux sdhci */
#define SDIF_CLOCK_STABLE_TIMEOUT_US 150000

/* Time for the slot supply to settle, as Linux waits in mmc_power_up() */
#define SDIF_SLOT_POWER_ON_MS 10

/* Longest wait for the card detect to settle and see a card after a reset */
#define SDIF_DETECT_TIMEOUT_MS	    100
/* How long a new card has to stay, Linux sdhci waits as long */
#define SDIF_DETECT_DEBOUNCE_MS	    200
/*
 * A card that comes back waits this long after the last one went, for the
 * slot supply to finish turning off. syscon takes about 1.14 s on the game
 * card slot.
 */
#define SDIF_SLOT_POWER_OFF_MS	    1200
/* JESD84 gives an MMC 1 s to finish powering up */
#define SDIF_MMC_OP_COND_TIMEOUT_MS 1000
/* The address the host gives an MMC */
#define SDIF_MMC_RCA		    1

/* The SD spec gives a card 1 s to finish powering up after ACMD41 */
#define SDIF_SD_OP_COND_TIMEOUT_MS 1000

/* Most CMD3 sent for an SD card to publish an address other than 0 */
#define SDIF_SD_RCA_TRIES 8

/* The SDIO spec gives a card 1 s to finish powering up */
#define SDIF_SDIO_OP_COND_TIMEOUT_MS 1000
/* Most CIS tuples looked at for the manufacturer ids */
#define SDIF_SDIO_CIS_MAX_TUPLES     64

/* Longest wait for the FIFO or the end of a transfer */
#define SDIF_DATA_TIMEOUT_MS 1000

/* Longest wait for an MMC to program written sectors */
#define SDIF_PROGRAM_TIMEOUT_MS 2000

/* The 8 clocks after a command before the card clock may stop */
#define SDIF_CLOCK_GATE_DELAY_US 1

#define SDIF_RESET_HW (1 << 0)
#define SDIF_RESET_SW (1 << 1)

struct sdif_host_info {
	void *base;
	bool secure_reset; /* The secure world finishes the reset */
};

static const struct sdif_host_info sdif_hosts[SDIF_HOST__MAX] = {
	[SDIF_HOST_EMMC] = {
		.base = SDIF_EMMC_BASE,
		.secure_reset = true,
	},
	[SDIF_HOST_GC] = { .base = SDIF_GC_BASE },
	[SDIF_HOST_WLAN_BT] = { .base = SDIF_WLAN_BT_BASE },
	[SDIF_HOST_MICRO_SD] = { .base = SDIF_MICRO_SD_BASE },
};

/* What the board has on this host */
static inline const struct sdif_slot *sdif_slot(enum sdif_host host)
{
	return &board_get()->sdif[host];
}

static inline void *sdif_registers(enum sdif_host host)
{
	return sdif_hosts[host].base;
}

static inline uint8_t sdhci_readb(enum sdif_host host, uint32_t reg)
{
	return read8(sdif_registers(host) + reg);
}

static inline uint16_t sdhci_readw(enum sdif_host host, uint32_t reg)
{
	return read16(sdif_registers(host) + reg);
}

static inline uint32_t sdhci_readl(enum sdif_host host, uint32_t reg)
{
	return read32(sdif_registers(host) + reg);
}

static inline void sdhci_writeb(enum sdif_host host, uint8_t val, uint32_t reg)
{
	write8(val, sdif_registers(host) + reg);
}

static inline void sdhci_writew(enum sdif_host host, uint16_t val, uint32_t reg)
{
	write16(val, sdif_registers(host) + reg);
}

static inline void sdhci_writel(enum sdif_host host, uint32_t val, uint32_t reg)
{
	write32(val, sdif_registers(host) + reg);
}

/*
 * The card detect has settled once it is stable and the card present bit has
 * caught up with the pin, which it trails by up to tens of microseconds
 */
static bool sdif_card_detect_settled(enum sdif_host host)
{
	const uint32_t state = sdhci_readl(host, SDHCI_PRESENT_STATE);

	return (state & SDHCI_CARD_STATE_STABLE) &&
	       !(state & SDHCI_CARD_PRESENT) ==
		       !(state & SDHCI_CARD_DETECT_PIN_LEVEL);
}

static void sdif_wait_card_stable(enum sdif_host host)
{
	POLL_UNTIL_MS(sdif_card_detect_settled(host), SDIF_DETECT_TIMEOUT_MS);
}

/* The board's setting for this SoC, before the host is put into reset */
static void sdif_misc_setup(const struct sdif_device *dev)
{
	const enum sdif_host host = dev->host;
	const struct sdif_slot *slot = sdif_slot(host);
	const uint32_t soc =
		pervasive_get_soc_revision() & PERVASIVE_SOC_REVISION_MASK;

	if (soc == PERVASIVE_SOC_REVISION_0) {
		if (slot->config_rev0 != SDIF_NO_SETTING)
			pervasive_sdif_set_config(host, slot->config_rev0);
	} else if (soc == PERVASIVE_SOC_REVISION_1) {
		const int mode =
			dev->sd_mode ? slot->sd_mode_rev1 : slot->mode_rev1;

		if (mode != SDIF_NO_SETTING)
			pervasive_sdif_set_mode(host, mode);
	}
}

/* Whether an SD card needs another mode than the one the slot started with */
static bool sdif_needs_sd_mode(const struct sdif_device *dev)
{
	const uint32_t soc =
		pervasive_get_soc_revision() & PERVASIVE_SOC_REVISION_MASK;

	return soc == PERVASIVE_SOC_REVISION_1 &&
	       sdif_slot(dev->host)->sd_mode_rev1 && !dev->sd_mode;
}

/*
 * Whether the code that ran before left the host working: running, with its
 * internal clock stable and the card powered. The card clock does not count,
 * it can be gated between commands.
 */
static bool sdif_host_is_up(enum sdif_host host)
{
	const uint16_t clock = SDHCI_CLOCK_INT_EN | SDHCI_CLOCK_INT_STABLE;

	/* Without its clock a register read would hang */
	return pervasive_sdif_is_running(host) &&
	       (sdhci_readw(host, SDHCI_CLOCK_CONTROL) & clock) == clock &&
	       (sdhci_readb(host, SDHCI_POWER_CONTROL) & SDHCI_POWER_ON);
}

static void sdif_reset_enter(const struct sdif_device *dev)
{
	const enum sdif_host host = dev->host;

	if (host == SDIF_HOST_EMMC && !(dev->flags & SDIF_INIT_FORCE_RESET) &&
	    sdif_host_is_up(host)) {
		return;
	}

	pervasive_sdif_reset_enable(host);
	if (sdif_hosts[host].secure_reset) {
		smc(SMC_SECURE_INTERRUPT, SMC_SECURE_INTERRUPT_EMMC_RESET, 0, 0,
		    0);
	}
}

static int sdif_reset(struct sdif_device *dev, int flags)
{
	const enum sdif_host host = dev->host;
	uint32_t enable;

	if (flags & SDIF_RESET_HW) {
		sdif_misc_setup(dev);
		sdif_reset_enter(dev);

		pervasive_sdif_reset_disable(host);
		pervasive_sdif_clock_enable(host);

		dev->voltages = sdif_slot(host)->voltages;
		pervasive_sdif_set_1v8(host,
				       !!(dev->voltages & MMC_VDD_165_195));
	}

	if (flags & SDIF_RESET_SW) {
		sdhci_writeb(host, SDHCI_RESET_ALL, SDHCI_SOFTWARE_RESET);
		if (!POLL_UNTIL(!(sdhci_readb(host, SDHCI_SOFTWARE_RESET) &
				  SDHCI_RESET_ALL),
				POLL_TRIES)) {
			return SDIF_ERROR_TIMEOUT;
		}

		sdhci_writeb(host, SDHCI_TIMEOUT_MAX, SDHCI_TIMEOUT_CONTROL);

		sdif_wait_card_stable(host);

		sdhci_writel(host, 0, SDHCI_INT_ENABLE);
		sdhci_writel(host, 0, SDHCI_SIGNAL_ENABLE);
		sdhci_writel(host, sdhci_readl(host, SDHCI_INT_STATUS),
			     SDHCI_INT_STATUS);

		POLL_UNTIL(sdhci_readl(host, SDHCI_INT_STATUS) == 0,
			   POLL_TRIES);

		enable = SDHCI_INT_RESPONSE | SDHCI_INT_DATA_END |
			 SDHCI_INT_DMA_END | SDHCI_INT_SPACE_AVAIL |
			 SDHCI_INT_DATA_AVAIL | SDHCI_INT_CARD_INSERT |
			 SDHCI_INT_CARD_REMOVE;
		if (sdif_slot(host)->cards & SDIF_SLOT_SDIO)
			enable |= SDHCI_INT_CARD_INT;

		enable |= SDHCI_INT_TIMEOUT | SDHCI_INT_CRC |
			  SDHCI_INT_END_BIT | SDHCI_INT_INDEX |
			  SDHCI_INT_DATA_TIMEOUT | SDHCI_INT_DATA_CRC |
			  SDHCI_INT_DATA_END_BIT | SDHCI_INT_ACMD12ERR |
			  SDHCI_INT_ADMA_ERROR;

		sdhci_writel(host, enable, SDHCI_INT_ENABLE);
		sdhci_writel(host, enable, SDHCI_SIGNAL_ENABLE);
	}

	return 0;
}

static void sdif_enable_card_clock(enum sdif_host host, bool enable)
{
	uint16_t clock = sdhci_readw(host, SDHCI_CLOCK_CONTROL);

	if (enable)
		clock |= SDHCI_CLOCK_CARD_EN;
	else
		clock &= ~SDHCI_CLOCK_CARD_EN;
	sdhci_writew(host, clock, SDHCI_CLOCK_CONTROL);
}

/*
 * An SDIO card needs its clock to raise interrupts, and any card needs it for
 * the whole of the slow bring up
 */
static bool sdif_gates_clock(const struct sdif_device *dev)
{
	return (dev->flags & SDIF_INIT_GATE_CLOCK) && dev->ready &&
	       !(sdif_slot(dev->host)->cards & SDIF_SLOT_SDIO);
}

/* Run the card clock at the base clock divided by 2 * divider */
/* SDIF_ERROR_TIMEOUT when the internal clock does not settle */
static int sdif_set_clock(enum sdif_host host, uint16_t divider)
{
	uint16_t clockctrl;

	sdhci_writew(host, 0, SDHCI_CLOCK_CONTROL);

	clockctrl = SDHCI_CLOCK_INT_EN |
		    (divider & SDHCI_DIV_MASK) << SDHCI_DIVIDER_SHIFT |
		    ((divider & SDHCI_DIV_HI_MASK) >> SDHCI_DIV_MASK_LEN)
			    << SDHCI_DIVIDER_HI_SHIFT;

	sdhci_writew(host, clockctrl, SDHCI_CLOCK_CONTROL);

	if (!POLL_UNTIL_US(sdhci_readw(host, SDHCI_CLOCK_CONTROL) &
				   SDHCI_CLOCK_INT_STABLE,
			   SDIF_CLOCK_STABLE_TIMEOUT_US)) {
		return SDIF_ERROR_TIMEOUT;
	}

	/* It stays on, unless sdif_send_cmd_dma() gates it between commands */
	sdif_enable_card_clock(host, true);
	return 0;
}

static int sdif_bus_voltage_select(enum sdif_host host, uint8_t voltage)
{
	uint8_t tmp8;
	int ret;

	sdif_wait_card_stable(host);

	if (sdhci_readl(host, SDHCI_PRESENT_STATE) & SDHCI_CARD_PRESENT) {
		if (sdif_slot(host)->set_power) {
			if (sdif_slot(host)->set_power(true) < 0)
				return SDIF_ERROR_BUSY;
			mdelay(SDIF_SLOT_POWER_ON_MS);
		}

		tmp8 = sdhci_readb(host, SDHCI_POWER_CONTROL);
		tmp8 &= ~SDHCI_POWER_ON;
		sdhci_writeb(host, tmp8, SDHCI_POWER_CONTROL);

		tmp8 = sdhci_readb(host, SDHCI_POWER_CONTROL);
		tmp8 |= voltage;
		sdhci_writeb(host, tmp8, SDHCI_POWER_CONTROL);

		tmp8 = sdhci_readb(host, SDHCI_POWER_CONTROL);
		tmp8 |= SDHCI_POWER_ON;
		sdhci_writeb(host, tmp8, SDHCI_POWER_CONTROL);

		ret = sdif_set_clock(host, SDIF_CLOCK_DIV_POWER_UP);
		if (ret)
			return ret;

		sdhci_writeb(host, 0, SDHCI_HOST_CONTROL);
	}

	return 0;
}

/* Power the card with the highest voltage the slot has */
static int sdif_card_power_up(const struct sdif_device *dev)
{
	uint8_t voltage;

	if (dev->voltages & (MMC_VDD_32_33 | MMC_VDD_33_34))
		voltage = SDHCI_POWER_330;
	else if (dev->voltages & (MMC_VDD_29_30 | MMC_VDD_30_31))
		voltage = SDHCI_POWER_300;
	else if (dev->voltages & MMC_VDD_165_195)
		voltage = SDHCI_POWER_180;
	else
		voltage = 0;

	return sdif_bus_voltage_select(dev->host, voltage);
}

static void sdhci_cmd_done(enum sdif_host host, struct mmc_cmd *cmd)
{
	int i;
	if (cmd->resp_type & MMC_RSP_136) {
		/* CRC is stripped so we need to do some shifting. */
		for (i = 0; i < 4; i++) {
			cmd->response[i] =
				sdhci_readl(host, SDHCI_RESPONSE + (3 - i) * 4)
				<< 8;
			if (i != 3) {
				cmd->response[i] |= sdhci_readb(
					host, SDHCI_RESPONSE + (3 - i) * 4 - 1);
			}
		}
	} else {
		cmd->response[0] = sdhci_readl(host, SDHCI_RESPONSE);
	}
}

static void sdif_reset_lines(enum sdif_host host, uint8_t lines)
{
	sdhci_writeb(host, lines, SDHCI_SOFTWARE_RESET);
	POLL_UNTIL_MS(!(sdhci_readb(host, SDHCI_SOFTWARE_RESET) & lines),
		      SDIF_DATA_TIMEOUT_MS);
}

/* Wait for one of bits in the interrupt status, false on an error */
static bool sdif_wait_int(enum sdif_host host, uint32_t bits)
{
	uint32_t stat = 0;

	return POLL_UNTIL_MS((stat = sdhci_readl(host, SDHCI_INT_STATUS)) &
				     (bits | SDHCI_INT_ERROR),
			     SDIF_DATA_TIMEOUT_MS) &&
	       !(stat & SDHCI_INT_ERROR);
}

/* Move the data of a command through the FIFO, a block at a time */
static int sdif_transfer_pio(enum sdif_host host, const struct mmc_data *data)
{
	const bool read = data->flags == MMC_DATA_READ;
	const uint32_t ready =
		read ? SDHCI_INT_DATA_AVAIL : SDHCI_INT_SPACE_AVAIL;
	uint8_t *dest = data->dest;
	const uint8_t *src = data->src;
	uint32_t word;

	for (uint32_t block = 0; block < data->blocks; block++) {
		if (!sdif_wait_int(host, ready))
			return -1;
		sdhci_writel(host, ready, SDHCI_INT_STATUS);

		/* memcpy, the buffer may be unaligned */
		for (uint32_t i = 0; i < data->blocksize; i += 4) {
			if (read) {
				word = sdhci_readl(host, SDHCI_BUFFER);
				memcpy(dest + i, &word, sizeof(word));
			} else {
				memcpy(&word, src + i, sizeof(word));
				sdhci_writel(host, word, SDHCI_BUFFER);
			}
		}
		dest += data->blocksize;
		src += data->blocksize;
	}

	if (!sdif_wait_int(host, SDHCI_INT_DATA_END))
		return -1;

	return 0;
}

/* By DMA when it is on, there are descriptors and buf is aligned for ADMA2 */
static bool sdif_dma_ok(const struct sdif_device *dev, const void *buf)
{
	return dev->dma && dev->dma_desc &&
	       !((uintptr_t)buf % SDHCI_ADMA2_ALIGN);
}

/* Most sectors one command moves, by DMA as many as the descriptors cover */
static uint32_t sdif_max_blocks(const struct sdif_device *dev, const void *buf)
{
	if (!sdif_dma_ok(dev, buf))
		return SDIF_MAX_BLOCKS;

	const uint32_t blocks =
		dev->dma_desc_count * (SDHCI_ADMA2_MAX_LEN / SDIF_SECTOR_SIZE);

	return min(blocks, SDIF_MAX_BLOCKS);
}

/*
 * Describe size bytes at buf. The payload runs with the MMU and the caches
 * off, so buf is a physical address and needs no cache maintenance.
 */
static void sdif_adma_fill(struct sdhci_adma2_desc *desc, const void *buf,
			   uint32_t size)
{
	uintptr_t addr = (uintptr_t)buf;

	while (size) {
		const uint32_t len = min(size, SDHCI_ADMA2_MAX_LEN);

		desc->attr = SDHCI_ADMA2_VALID | SDHCI_ADMA2_TRAN;
		desc->len = (uint16_t)len;
		desc->addr = addr;
		addr += len;
		size -= len;
		desc++;
	}
	desc[-1].attr |= SDHCI_ADMA2_END;
	dsb();
}

/* Send a command, its data through the FIFO or by the ADMA2 table adma */
static int sdif_run_cmd(enum sdif_host host, struct mmc_cmd *cmd,
			const struct mmc_data *data,
			const struct sdhci_adma2_desc *adma)
{
	unsigned int stat = 0;
	int ret = 0;
	uint32_t mask, flags, tries, mode = 0;

	mask = SDHCI_CMD_INHIBIT | SDHCI_DATA_INHIBIT;

	/* We shouldn't wait for data inihibit for stop commands, even
	   though they might use busy signaling */
	if (cmd->cmdidx == MMC_CMD_STOP_TRANSMISSION ||
	    ((cmd->cmdidx == MMC_CMD_SEND_TUNING_BLOCK ||
	      cmd->cmdidx == MMC_CMD_SEND_TUNING_BLOCK_HS200) &&
	     !data)) {
		mask &= ~SDHCI_DATA_INHIBIT;
	}

	/* Up to a second for the previous command to finish */
	tries = 1000;
	while (sdhci_readl(host, SDHCI_PRESENT_STATE) & mask) {
		if (!--tries)
			return -1;
		udelay(1000);
	}

	mask = SDHCI_INT_RESPONSE;
	if ((cmd->cmdidx == MMC_CMD_SEND_TUNING_BLOCK ||
	     cmd->cmdidx == MMC_CMD_SEND_TUNING_BLOCK_HS200) &&
	    !data) {
		mask = SDHCI_INT_DATA_AVAIL;
	}

	if (!(cmd->resp_type & MMC_RSP_PRESENT)) {
		flags = SDHCI_CMD_RESP_NONE;
	} else if (cmd->resp_type & MMC_RSP_136) {
		flags = SDHCI_CMD_RESP_LONG;
	} else if (cmd->resp_type & MMC_RSP_BUSY) {
		flags = SDHCI_CMD_RESP_SHORT_BUSY;
		mask |= SDHCI_INT_DATA_END;
	} else {
		flags = SDHCI_CMD_RESP_SHORT;
	}

	if (cmd->resp_type & MMC_RSP_CRC)
		flags |= SDHCI_CMD_CRC;
	if (cmd->resp_type & MMC_RSP_OPCODE)
		flags |= SDHCI_CMD_INDEX;
	if (data || cmd->cmdidx == MMC_CMD_SEND_TUNING_BLOCK ||
	    cmd->cmdidx == MMC_CMD_SEND_TUNING_BLOCK_HS200) {
		flags |= SDHCI_CMD_DATA;
	}

	/* Set Transfer mode regarding to data flag */
	if (data) {
		if (data->blocks > 1)
			mode |= SDHCI_TRNS_MULTI | SDHCI_TRNS_BLK_CNT_EN;

		if (data->flags == MMC_DATA_READ)
			mode |= SDHCI_TRNS_READ;

		sdhci_writew(host,
			     SDHCI_MAKE_BLKSZ(SDHCI_DEFAULT_BOUNDARY_ARG,
					      data->blocksize),
			     SDHCI_BLOCK_SIZE);
		sdhci_writew(host, data->blocks, SDHCI_BLOCK_COUNT);

		uint8_t ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);
		ctrl &= ~SDHCI_CTRL_DMA_MASK;
		if (adma) {
			ctrl |= SDHCI_CTRL_ADMA32;
			mode |= SDHCI_TRNS_DMA;
			sdhci_writel(host, (uintptr_t)adma, SDHCI_ADMA_ADDRESS);
		}
		sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
		sdhci_writew(host, mode, SDHCI_TRANSFER_MODE);
	}

	sdhci_writel(host, cmd->cmdarg, SDHCI_ARGUMENT);
	sdhci_writew(host, SDHCI_MAKE_CMD(cmd->cmdidx, flags), SDHCI_COMMAND);
	tries = POLL_TRIES;
	do {
		stat = sdhci_readl(host, SDHCI_INT_STATUS);
		if (stat & SDHCI_INT_ERROR)
			break;
	} while ((stat & mask) != mask && --tries);

	if ((stat & (SDHCI_INT_ERROR | mask)) == mask) {
		sdhci_cmd_done(host, cmd);
		sdhci_writel(host, mask, SDHCI_INT_STATUS);
	} else {
		ret = -1;
	}

	if (!ret && data && adma)
		ret = sdif_wait_int(host, SDHCI_INT_DATA_END) ? 0 : -1;
	else if (!ret && data)
		ret = sdif_transfer_pio(host, data);

	stat = sdhci_readl(host, SDHCI_INT_STATUS);
	sdhci_writel(host, SDHCI_INT_ALL_MASK, SDHCI_INT_STATUS);
	if (!ret)
		return 0;

	/* A failed command leaves its lines for a reset */
	if (stat & SDHCI_INT_CMD_ERRORS)
		sdif_reset_lines(host, SDHCI_RESET_CMD);
	if (data || (stat & SDHCI_INT_DATA_ERRORS))
		sdif_reset_lines(host, SDHCI_RESET_DATA);

	if (stat & SDHCI_INT_TIMEOUT)
		return SDIF_ERROR_TIMEOUT;
	else
		return SDIF_ERROR_COMM;
}

/*
 * Send a command to the card. With the gating on, its clock only runs until
 * the command and its data are through. The card gets 8 clocks more to finish,
 * as the SD and MMC specs ask, which is under 1 us at any transfer clock.
 */
static int sdif_send_cmd_dma(const struct sdif_device *dev, struct mmc_cmd *cmd,
			     const struct mmc_data *data,
			     const struct sdhci_adma2_desc *adma)
{
	const enum sdif_host host = dev->host;
	int ret;

	if (!sdif_gates_clock(dev))
		return sdif_run_cmd(host, cmd, data, adma);

	sdif_enable_card_clock(host, true);
	ret = sdif_run_cmd(host, cmd, data, adma);
	udelay(SDIF_CLOCK_GATE_DELAY_US);
	sdif_enable_card_clock(host, false);

	return ret;
}

static int sdif_send_cmd(const struct sdif_device *dev, struct mmc_cmd *cmd,
			 const struct mmc_data *data)
{
	return sdif_send_cmd_dma(dev, cmd, data, nullptr);
}

static int sdif_mmc_go_idle(const struct sdif_device *dev)
{
	struct mmc_cmd cmd;

	cmd.cmdidx = MMC_CMD_GO_IDLE_STATE;
	cmd.cmdarg = 0;
	cmd.resp_type = MMC_RSP_NONE;

	return sdif_send_cmd(dev, &cmd, nullptr);
}

static int sdif_mmc_send_if_cond(struct sdif_device *dev)
{
	struct mmc_cmd cmd;
	int err;

	cmd.cmdidx = SD_CMD_SEND_IF_COND;
	/* We set the bit if the host supports voltages between 2.7 and 3.6 V */
	cmd.cmdarg = ((dev->voltages &
		       (MMC_VDD_27_28 | MMC_VDD_28_29 | MMC_VDD_29_30 |
			MMC_VDD_30_31 | MMC_VDD_31_32 | MMC_VDD_32_33 |
			MMC_VDD_33_34 | MMC_VDD_34_35 | MMC_VDD_35_36)) !=
		      0) << 8 |
		     SDIF_IF_COND_CHECK;
	cmd.resp_type = MMC_RSP_R7;

	err = sdif_send_cmd(dev, &cmd, nullptr);
	if (err)
		return err;

	if ((cmd.response[0] & 0xff) != SDIF_IF_COND_CHECK)
		return SDIF_ERROR_NOTSUPP;
	else
		dev->version = SD_VERSION_2;

	return 0;
}

/* The EXT_CSD of the selected MMC, for its size */
static int sdif_mmc_read_ext_csd(struct sdif_device *dev)
{
	uint8_t ext_csd[MMC_EXT_CSD_SIZE];
	struct mmc_cmd cmd = {
		.cmdidx = MMC_CMD_SEND_EXT_CSD,
		.resp_type = MMC_RSP_R1,
	};
	const struct mmc_data data = {
		.dest = ext_csd,
		.flags = MMC_DATA_READ,
		.blocks = 1,
		.blocksize = sizeof(ext_csd),
	};
	const int ret = sdif_send_cmd(dev, &cmd, &data);

	if (ret)
		return ret;

	dev->sectors = ext_csd[MMC_EXT_CSD_SEC_CNT] |
		       ext_csd[MMC_EXT_CSD_SEC_CNT + 1] << 8 |
		       ext_csd[MMC_EXT_CSD_SEC_CNT + 2] << 16 |
		       (uint32_t)ext_csd[MMC_EXT_CSD_SEC_CNT + 3] << 24;
	dev->card_type = ext_csd[MMC_EXT_CSD_CARD_TYPE];
	dev->ext_csd_rev = ext_csd[MMC_EXT_CSD_REV];

	return 0;
}

/* CMD13, the card status of the selected MMC */
static int sdif_mmc_send_status(const struct sdif_device *dev, uint32_t *status)
{
	struct mmc_cmd cmd = {
		.cmdidx = MMC_CMD_SEND_STATUS,
		.cmdarg = dev->rca << 16,
		.resp_type = MMC_RSP_R1,
	};
	const int ret = sdif_send_cmd(dev, &cmd, nullptr);

	*status = cmd.response[0];
	return ret;
}

/* CMD6, write a byte of the EXT_CSD and check that the MMC took it */
static int sdif_mmc_switch(const struct sdif_device *dev, uint8_t index,
			   uint8_t value)
{
	struct mmc_cmd cmd = {
		.cmdidx = MMC_CMD_SWITCH,
		.cmdarg = MMC_SWITCH_ARG(index, value),
		.resp_type = MMC_RSP_R1B,
	};
	uint32_t status;
	int ret;

	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;

	ret = sdif_mmc_send_status(dev, &status);
	if (ret)
		return ret;
	if (status & MMC_STATUS_SWITCH_ERROR)
		return SDIF_ERROR_COMM;

	return 0;
}

/* High speed timing at the full base clock, then the data lines of the slot */
static int sdif_mmc_set_bus(struct sdif_device *dev)
{
	const enum sdif_host host = dev->host;
	uint16_t divider = 1;
	uint8_t ctrl;
	int ret;

	if (dev->card_type &
	    (MMC_EXT_CSD_CARD_TYPE_26 | MMC_EXT_CSD_CARD_TYPE_52)) {
		ret = sdif_mmc_switch(dev, MMC_EXT_CSD_HS_TIMING, 1);
		if (ret)
			return ret;
		divider = 0;
	}

	ret = sdif_set_clock(host, divider);
	if (ret)
		return ret;
	ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);
	if (divider == 0)
		ctrl |= SDHCI_CTRL_HISPD;
	sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
	dev->clock_hz = divider ? SDIF_BASE_CLOCK_HZ / (2 * divider)
				: SDIF_BASE_CLOCK_HZ;

	const uint8_t width = sdif_slot(host)->bus_width;

	ret = sdif_mmc_switch(dev, MMC_EXT_CSD_BUS_WIDTH,
			      width == 8 ? MMC_EXT_CSD_BUS_WIDTH_8
					 : MMC_EXT_CSD_BUS_WIDTH_4);
	if (ret)
		return ret;

	ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);
	ctrl &= ~(SDHCI_CTRL_4BITBUS | SDHCI_CTRL_8BITBUS);
	ctrl |= width == 8 ? SDHCI_CTRL_8BITBUS : SDHCI_CTRL_4BITBUS;
	sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
	dev->bus_width = width;

	return 0;
}

/* CMD1 until the MMC is powered up, asking for sectors at the slot voltages */
static int sdif_mmc_send_op_cond(struct sdif_device *dev)
{
	const uint32_t start = timer_get_us();
	struct mmc_cmd cmd;
	int ret;

	do {
		cmd.cmdidx = MMC_CMD_SEND_OP_COND;
		cmd.cmdarg = MMC_OCR_ACCESS_SECTOR | dev->voltages;
		cmd.resp_type = MMC_RSP_R3;
		ret = sdif_send_cmd(dev, &cmd, nullptr);
		if (!ret && (cmd.response[0] & MMC_OCR_BUSY)) {
			dev->ocr = cmd.response[0];
			return 0;
		}
		mdelay(1);
	} while (timer_get_us() - start < SDIF_MMC_OP_COND_TIMEOUT_MS * 1000);

	return SDIF_ERROR_TIMEOUT;
}

/* Identify an MMC, give it an address and select it */
static int sdif_mmc_identify(struct sdif_device *dev)
{
	const enum sdif_host host = dev->host;
	struct mmc_cmd cmd;
	int ret;

	ret = sdif_mmc_go_idle(dev);
	if (ret)
		return ret;

	ret = sdif_set_clock(host, SDIF_CLOCK_DIV_IDENTIFY);
	if (ret)
		return ret;

	ret = sdif_mmc_send_op_cond(dev);
	if (ret)
		return ret;

	cmd.cmdidx = MMC_CMD_ALL_SEND_CID;
	cmd.cmdarg = 0;
	cmd.resp_type = MMC_RSP_R2;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;
	memcpy(dev->cid, cmd.response, sizeof(dev->cid));

	cmd.cmdidx = MMC_CMD_SET_RELATIVE_ADDR;
	cmd.cmdarg = SDIF_MMC_RCA << 16;
	cmd.resp_type = MMC_RSP_R1;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;
	dev->rca = SDIF_MMC_RCA;

	cmd.cmdidx = MMC_CMD_SEND_CSD;
	cmd.cmdarg = dev->rca << 16;
	cmd.resp_type = MMC_RSP_R2;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;
	memcpy(dev->csd, cmd.response, sizeof(dev->csd));

	cmd.cmdidx = MMC_CMD_SELECT_CARD;
	cmd.cmdarg = dev->rca << 16;
	cmd.resp_type = MMC_RSP_R1;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;

	ret = sdif_mmc_read_ext_csd(dev);
	if (ret)
		return ret;

	return sdif_mmc_set_bus(dev);
}

/* CMD52, one byte of an SDIO function, out may be null */
static int sdif_io_rw_direct(const struct sdif_device *dev, bool write,
			     uint8_t function, uint32_t addr, uint8_t in,
			     uint8_t *out)
{
	struct mmc_cmd cmd = {
		.cmdidx = SD_IO_RW_DIRECT,
		.cmdarg = SDIO_RW_DIRECT_ARG(write, function, addr, in),
		.resp_type = MMC_RSP_R5,
	};
	const int ret = sdif_send_cmd(dev, &cmd, nullptr);

	if (ret)
		return ret;
	if (cmd.response[0] & SDIO_R5_ERRORS)
		return SDIF_ERROR_COMM;
	if (out)
		*out = SDIO_R5_DATA(cmd.response[0]);

	return 0;
}

static int sdif_io_read(const struct sdif_device *dev, uint8_t function,
			uint32_t addr, uint8_t *value)
{
	return sdif_io_rw_direct(dev, false, function, addr, 0, value);
}

static int sdif_io_write(const struct sdif_device *dev, uint8_t function,
			 uint32_t addr, uint8_t value)
{
	return sdif_io_rw_direct(dev, true, function, addr, value, nullptr);
}

/*
 * CMD5 until the card is powered up, asking for the voltages it offers. An
 * SDIO chip has a supply of its own, the host only drives its signals.
 */
static int sdif_sdio_send_op_cond(struct sdif_device *dev)
{
	struct mmc_cmd cmd = {
		.cmdidx = SD_IO_SEND_OP_COND,
		.resp_type = MMC_RSP_R4,
	};
	int ret = sdif_send_cmd(dev, &cmd, nullptr);

	if (ret)
		return ret;

	const uint32_t voltages = cmd.response[0] & SDIO_OCR_VOLTAGES;
	const uint32_t start = timer_get_us();

	do {
		cmd.cmdidx = SD_IO_SEND_OP_COND;
		cmd.cmdarg = voltages;
		cmd.resp_type = MMC_RSP_R4;
		ret = sdif_send_cmd(dev, &cmd, nullptr);
		if (!ret && (cmd.response[0] & SDIO_OCR_READY)) {
			dev->ocr = cmd.response[0];
			return 0;
		}
		mdelay(1);
	} while (timer_get_us() - start < SDIF_SDIO_OP_COND_TIMEOUT_MS * 1000);

	return SDIF_ERROR_TIMEOUT;
}

/* The manufacturer and card ids, from the MANFID tuple of the common CIS */
static int sdif_sdio_read_ids(struct sdif_device *dev)
{
	uint8_t byte, body[4];
	uint32_t ptr = 0;
	int ret;

	for (int i = 0; i < 3; i++) {
		ret = sdif_io_read(dev, 0, SDIO_CCCR_CIS + i, &byte);
		if (ret)
			return ret;
		ptr |= (uint32_t)byte << (8 * i);
	}

	for (int n = 0; n < SDIF_SDIO_CIS_MAX_TUPLES; n++) {
		uint8_t code, size;

		if (ptr + 1 > SDIO_MAX_ADDRESS)
			return SDIF_ERROR_COMM;
		ret = sdif_io_read(dev, 0, ptr, &code);
		if (ret)
			return ret;
		if (code == SDIO_CISTPL_END)
			break;
		if (code == SDIO_CISTPL_NULL) {
			ptr++;
			continue;
		}
		ret = sdif_io_read(dev, 0, ptr + 1, &size);
		if (ret)
			return ret;

		if (code == SDIO_CISTPL_MANFID && size >= sizeof(body)) {
			for (uint32_t i = 0; i < sizeof(body); i++) {
				ret = sdif_io_read(dev, 0, ptr + 2 + i,
						   &body[i]);
				if (ret)
					return ret;
			}
			dev->vendor = body[0] | body[1] << 8;
			dev->device = body[2] | body[3] << 8;
			break;
		}
		ptr += 2 + size;
	}

	return 0;
}

/* The 4 bit bus when the card has it, and high speed when it supports it */
static int sdif_sdio_set_bus(struct sdif_device *dev)
{
	const enum sdif_host host = dev->host;
	uint8_t caps, value, ctrl;
	uint16_t divider = 1;
	int ret;

	ret = sdif_io_read(dev, 0, SDIO_CCCR_CAPS, &caps);
	if (ret)
		return ret;

	dev->bus_width = 1;
	if (sdif_slot(host)->bus_width >= 4 &&
	    (!(caps & SDIO_CCCR_CAP_LSC) || (caps & SDIO_CCCR_CAP_4BLS))) {
		ret = sdif_io_read(dev, 0, SDIO_CCCR_IF, &value);
		if (!ret) {
			ret = sdif_io_write(dev, 0, SDIO_CCCR_IF,
					    (value & ~SDIO_BUS_WIDTH_MASK) |
						    SDIO_BUS_WIDTH_4BIT);
		}
		if (ret)
			return ret;

		ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);
		ctrl &= ~(SDHCI_CTRL_4BITBUS | SDHCI_CTRL_8BITBUS);
		ctrl |= SDHCI_CTRL_4BITBUS;
		sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
		dev->bus_width = 4;
	}

	/* A low speed card stays at the identification clock */
	if (caps & SDIO_CCCR_CAP_LSC) {
		dev->clock_hz =
			SDIF_BASE_CLOCK_HZ / (2 * SDIF_CLOCK_DIV_IDENTIFY);
		return 0;
	}

	ret = sdif_io_read(dev, 0, SDIO_CCCR_SPEED, &value);
	if (ret)
		return ret;
	if (value & SDIO_SPEED_SHS) {
		ret = sdif_io_write(dev, 0, SDIO_CCCR_SPEED,
				    value | SDIO_SPEED_EHS);
		if (ret)
			return ret;
		divider = 0;
	}

	/* 48 MHz at high speed, else 24 MHz, under the 25 MHz of default speed */
	ret = sdif_set_clock(host, divider);
	if (ret)
		return ret;
	ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);
	if (divider == 0)
		ctrl |= SDHCI_CTRL_HISPD;
	sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
	dev->clock_hz = divider ? SDIF_BASE_CLOCK_HZ / (2 * divider)
				: SDIF_BASE_CLOCK_HZ;

	return 0;
}

/* Identify an SDIO card, take the address it publishes, select it */
static int sdif_sdio_identify(struct sdif_device *dev)
{
	const enum sdif_host host = dev->host;
	struct mmc_cmd cmd;
	int ret;

	ret = sdif_mmc_go_idle(dev);
	if (ret)
		return ret;

	ret = sdif_set_clock(host, SDIF_CLOCK_DIV_IDENTIFY);
	if (ret)
		return ret;

	ret = sdif_sdio_send_op_cond(dev);
	if (ret)
		return ret;
	dev->functions = SDIO_OCR_FUNCTIONS(dev->ocr);

	cmd.cmdidx = MMC_CMD_SET_RELATIVE_ADDR;
	cmd.cmdarg = 0;
	cmd.resp_type = MMC_RSP_R6;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;
	dev->rca = cmd.response[0] >> 16;

	cmd.cmdidx = MMC_CMD_SELECT_CARD;
	cmd.cmdarg = dev->rca << 16;
	cmd.resp_type = MMC_RSP_R1;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;

	ret = sdif_sdio_read_ids(dev);
	if (ret)
		return ret;

	return sdif_sdio_set_bus(dev);
}

/*
 * CMD55 and then cmd, an application command of the SD card at dev->rca, or
 * of every card before it has an address
 */
static int sdif_sd_app_cmd(const struct sdif_device *dev, struct mmc_cmd *cmd,
			   const struct mmc_data *data)
{
	struct mmc_cmd app = {
		.cmdidx = SD_CMD_APP_CMD,
		.cmdarg = dev->rca << 16,
		.resp_type = MMC_RSP_R1,
	};
	const int ret = sdif_send_cmd(dev, &app, nullptr);

	if (ret)
		return ret;
	if (!(app.response[0] & SD_STATUS_APP_CMD))
		return SDIF_ERROR_NOTSUPP;

	return sdif_send_cmd(dev, cmd, data);
}

/*
 * ACMD41 until the SD card is powered up, asking for the slot voltages and,
 * when it echoed CMD8, for high capacity. An MMC does not answer.
 */
static int sdif_sd_send_op_cond(struct sdif_device *dev)
{
	const uint32_t start = timer_get_us();
	struct mmc_cmd cmd;
	int ret;

	do {
		cmd.cmdidx = SD_CMD_APP_SEND_OP_COND;
		cmd.cmdarg = dev->voltages;
		if (dev->version == SD_VERSION_2)
			cmd.cmdarg |= SD_OCR_CCS;
		cmd.resp_type = MMC_RSP_R3;
		ret = sdif_sd_app_cmd(dev, &cmd, nullptr);
		if (ret)
			return ret;
		if (cmd.response[0] & MMC_OCR_BUSY) {
			dev->ocr = cmd.response[0];
			if (!dev->version)
				dev->version = SD_VERSION_1;
			return 0;
		}
		mdelay(1);
	} while (timer_get_us() - start < SDIF_SD_OP_COND_TIMEOUT_MS * 1000);

	return SDIF_ERROR_TIMEOUT;
}

/* A field of a 128 bit register held bits 127:96 first, like the CSD */
static uint32_t sdif_reg_bits(const uint32_t reg[4], uint32_t start,
			      uint32_t size)
{
	const uint32_t word = 3 - start / 32;
	const uint32_t shift = start % 32;
	uint32_t bits = reg[word] >> shift;

	if (shift + size > 32)
		bits |= reg[word - 1] << (32 - shift);

	return size < 32 ? bits & (BIT(size) - 1) : bits;
}

/* The size of an SD card from its CSD, up to 2 TiB */
static int sdif_sd_read_capacity(struct sdif_device *dev)
{
	const uint32_t *csd = dev->csd;
	uint64_t sectors;

	switch (sdif_reg_bits(csd, SD_CSD_STRUCTURE)) {
	case SD_CSD_STRUCTURE_V1: {
		const uint64_t blocks =
			(uint64_t)(sdif_reg_bits(csd, SD_CSD_C_SIZE_V1) + 1)
			<< (sdif_reg_bits(csd, SD_CSD_C_SIZE_MULT) + 2);

		sectors = (blocks << sdif_reg_bits(csd, SD_CSD_READ_BL_LEN)) /
			  SDIF_SECTOR_SIZE;
		break;
	}
	case SD_CSD_STRUCTURE_V2:
		/* In units of 512 KiB */
		sectors = (uint64_t)(sdif_reg_bits(csd, SD_CSD_C_SIZE_V2) + 1)
			  << 10;
		break;
	default:
		return SDIF_ERROR_NOTSUPP;
	}

	dev->sectors = min(sectors, UINT32_MAX);
	return 0;
}

/* The spec version an SD card follows, from its SCR */
static uint32_t sdif_sd_scr_version(const uint8_t scr[SD_SCR_SIZE])
{
	if (SD_SCR_SPEC(scr) == 0)
		return SD_VERSION(1, 0, 0);
	if (SD_SCR_SPEC(scr) == 1)
		return SD_VERSION(1, 10, 0);
	if (SD_SCR_SPECX(scr))
		return SD_VERSION(4 + SD_SCR_SPECX(scr), 0, 0);
	if (SD_SCR_SPEC4(scr))
		return SD_VERSION(4, 0, 0);
	if (SD_SCR_SPEC3(scr))
		return SD_VERSION(3, 0, 0);
	return SD_VERSION_2;
}

/* ACMD51, the SCR of the selected SD card */
static int sdif_sd_read_scr(struct sdif_device *dev)
{
	struct mmc_cmd cmd = {
		.cmdidx = SD_CMD_APP_SEND_SCR,
		.resp_type = MMC_RSP_R1,
	};
	const struct mmc_data data = {
		.dest = dev->scr,
		.flags = MMC_DATA_READ,
		.blocks = 1,
		.blocksize = sizeof(dev->scr),
	};
	const int ret = sdif_sd_app_cmd(dev, &cmd, &data);

	if (ret)
		return ret;

	dev->version = sdif_sd_scr_version(dev->scr);
	return 0;
}

/* CMD6, check or set a function of group 1 and read the switch status */
static int sdif_sd_switch(const struct sdif_device *dev, uint8_t mode,
			  uint8_t value, uint8_t status[SD_SWITCH_STATUS_SIZE])
{
	struct mmc_cmd cmd = {
		.cmdidx = SD_CMD_SWITCH_FUNC,
		.cmdarg = SD_SWITCH_ARG(mode, value),
		.resp_type = MMC_RSP_R1,
	};
	const struct mmc_data data = {
		.dest = status,
		.flags = MMC_DATA_READ,
		.blocks = 1,
		.blocksize = SD_SWITCH_STATUS_SIZE,
	};

	return sdif_send_cmd(dev, &cmd, &data);
}

/*
 * High speed when the card takes CMD6, from version 1.10 of the spec, and
 * has the function. False when the card stays at default speed.
 */
static bool sdif_sd_high_speed(const struct sdif_device *dev)
{
	uint8_t status[SD_SWITCH_STATUS_SIZE];

	if (!(sdif_reg_bits(dev->csd, SD_CSD_CCC) & SD_CCC_SWITCH) ||
	    dev->version < SD_VERSION(1, 10, 0)) {
		return false;
	}

	if (sdif_sd_switch(dev, SD_SWITCH_CHECK, SD_SWITCH_HIGH_SPEED,
			   status) ||
	    !(status[SD_SWITCH_GROUP1_SUPPORT] & BIT(SD_SWITCH_HIGH_SPEED))) {
		return false;
	}

	return !sdif_sd_switch(dev, SD_SWITCH_SET, SD_SWITCH_HIGH_SPEED,
			       status) &&
	       (status[SD_SWITCH_GROUP1_SELECTED] & 0xF) ==
		       SD_SWITCH_HIGH_SPEED;
}

/* The 4 bit bus when the slot and the card have it, then high speed */
static int sdif_sd_set_bus(struct sdif_device *dev)
{
	const enum sdif_host host = dev->host;
	uint16_t divider = 1;
	int ret;

	dev->bus_width = 1;
	if (sdif_slot(host)->bus_width >= 4 && SD_SCR_BUS_WIDTH_4(dev->scr)) {
		struct mmc_cmd cmd = {
			.cmdidx = SD_CMD_APP_SET_BUS_WIDTH,
			.cmdarg = SD_BUS_WIDTH_4,
			.resp_type = MMC_RSP_R1,
		};

		ret = sdif_sd_app_cmd(dev, &cmd, nullptr);
		if (ret)
			return ret;

		uint8_t ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);

		ctrl &= ~(SDHCI_CTRL_4BITBUS | SDHCI_CTRL_8BITBUS);
		ctrl |= SDHCI_CTRL_4BITBUS;
		sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
		dev->bus_width = 4;
	}

	if (sdif_sd_high_speed(dev))
		divider = 0;

	/* 48 MHz at high speed, else 24 MHz, under the 25 MHz of default speed */
	ret = sdif_set_clock(host, divider);
	if (ret)
		return ret;
	uint8_t ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);

	if (divider == 0)
		ctrl |= SDHCI_CTRL_HISPD;
	sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
	dev->clock_hz = divider ? SDIF_BASE_CLOCK_HZ / (2 * divider)
				: SDIF_BASE_CLOCK_HZ;

	return 0;
}

/*
 * Power up an SD card. A card from version 2 of the spec echoes CMD8, an older
 * card or an MMC does not, and only an SD card answers ACMD41.
 */
static int sdif_sd_power_up(struct sdif_device *dev)
{
	int ret;

	ret = sdif_mmc_go_idle(dev);
	if (ret)
		return ret;

	ret = sdif_set_clock(dev->host, SDIF_CLOCK_DIV_IDENTIFY);
	if (ret)
		return ret;

	ret = sdif_mmc_send_if_cond(dev);
	if (ret && ret != SDIF_ERROR_TIMEOUT)
		return ret;

	return sdif_sd_send_op_cond(dev);
}

/*
 * Start the host over in the mode for SD cards, then power the card up again.
 * The mode is set before a host reset, but which card is in the slot is known
 * only once it answered.
 */
static int sdif_sd_switch_mode(struct sdif_device *dev)
{
	int ret;

	dev->sd_mode = true;
	dev->version = 0;
	dev->ocr = 0;

	ret = sdif_reset(dev, SDIF_RESET_HW | SDIF_RESET_SW);
	if (ret)
		return ret;

	ret = sdif_card_power_up(dev);
	if (ret)
		return ret;

	return sdif_sd_power_up(dev);
}

/*
 * Power up an SD card, then identify it, take the address it publishes and
 * select it
 */
static int sdif_sd_identify(struct sdif_device *dev)
{
	struct mmc_cmd cmd;
	int ret;

	ret = sdif_sd_power_up(dev);
	if (ret)
		return ret;

	if (sdif_needs_sd_mode(dev)) {
		ret = sdif_sd_switch_mode(dev);
		if (ret)
			return ret;
	}

	cmd.cmdidx = MMC_CMD_ALL_SEND_CID;
	cmd.cmdarg = 0;
	cmd.resp_type = MMC_RSP_R2;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;
	memcpy(dev->cid, cmd.response, sizeof(dev->cid));

	/* Address 0 is reserved, the card publishes another on the next CMD3 */
	for (int i = 0; i < SDIF_SD_RCA_TRIES && !dev->rca; i++) {
		cmd.cmdidx = MMC_CMD_SET_RELATIVE_ADDR;
		cmd.cmdarg = 0;
		cmd.resp_type = MMC_RSP_R6;
		ret = sdif_send_cmd(dev, &cmd, nullptr);
		if (ret)
			return ret;
		dev->rca = cmd.response[0] >> 16;
	}
	if (!dev->rca)
		return SDIF_ERROR_COMM;

	cmd.cmdidx = MMC_CMD_SEND_CSD;
	cmd.cmdarg = dev->rca << 16;
	cmd.resp_type = MMC_RSP_R2;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;
	memcpy(dev->csd, cmd.response, sizeof(dev->csd));

	ret = sdif_sd_read_capacity(dev);
	if (ret)
		return ret;

	cmd.cmdidx = MMC_CMD_SELECT_CARD;
	cmd.cmdarg = dev->rca << 16;
	cmd.resp_type = MMC_RSP_R1;
	ret = sdif_send_cmd(dev, &cmd, nullptr);
	if (ret)
		return ret;

	/* A standard capacity card is addressed in bytes, with blocks of 512 */
	if (!(dev->ocr & SD_OCR_CCS)) {
		cmd.cmdidx = MMC_CMD_SET_BLOCKLEN;
		cmd.cmdarg = SDIF_SECTOR_SIZE;
		cmd.resp_type = MMC_RSP_R1;
		ret = sdif_send_cmd(dev, &cmd, nullptr);
		if (ret)
			return ret;
	}

	ret = sdif_sd_read_scr(dev);
	if (ret)
		return ret;

	return sdif_sd_set_bus(dev);
}

/*
 * Bring up the card in the slot, trying each kind it takes in the order
 * Linux does: SDIO cards answer CMD5, SD cards ACMD41, an MMC neither.
 */
static int sdif_card_init(struct sdif_device *dev)
{
	const uint8_t cards = sdif_slot(dev->host)->cards;
	int ret;

	if (cards & SDIF_SLOT_SDIO) {
		ret = sdif_sdio_identify(dev);
		if (ret != SDIF_ERROR_TIMEOUT || !(cards & ~SDIF_SLOT_SDIO))
			return ret;
	}

	/* An MMC does not answer ACMD41, or does not take CMD55 as an SD card */
	if (cards & SDIF_SLOT_SD) {
		ret = sdif_sd_identify(dev);
		if ((ret != SDIF_ERROR_TIMEOUT && ret != SDIF_ERROR_NOTSUPP) ||
		    !(cards & SDIF_SLOT_MMC)) {
			return ret;
		}
	}

	return sdif_mmc_identify(dev);
}

int sdif_init(struct sdif_device *dev, enum sdif_host host)
{
	return sdif_init_flags(dev, host, 0);
}

int sdif_init_flags(struct sdif_device *dev, enum sdif_host host,
		    uint32_t flags)
{
	int ret;

	if (host >= SDIF_HOST__MAX)
		return SDIF_ERROR_INVALID_HOST;

	memset(dev, 0, sizeof(*dev));
	dev->host = host;
	dev->dma = true;
	dev->flags = flags;

	ret = sdif_reset(dev, SDIF_RESET_HW | SDIF_RESET_SW);
	if (ret)
		return ret;

	/*
	 * A soldered on card is always there, but the host only reports it a
	 * while after the reset, and hosts without a card are left unpowered
	 */
	if (sdif_slot(host)->non_removable &&
	    !POLL_UNTIL_MS(sdif_is_card_inserted(host),
			   SDIF_DETECT_TIMEOUT_MS)) {
		return SDIF_ERROR_TIMEOUT;
	}

	if (sdif_is_card_inserted(host)) {
		ret = sdif_card_power_up(dev);
		if (ret)
			return ret;

		ret = sdif_card_init(dev);
		if (ret)
			return ret;
		dev->ready = true;
		if (sdif_gates_clock(dev))
			sdif_enable_card_clock(host, false);
	}

	return 0;
}

int sdif_set_dma_descriptors(struct sdif_device *dev,
			     struct sdhci_adma2_desc *desc, uint32_t count)
{
	if (desc && (!count || (uintptr_t)desc % SDHCI_ADMA2_ALIGN))
		return SDIF_ERROR_ARGUMENT;

	dev->dma_desc = desc;
	dev->dma_desc_count = desc ? min(count, SDIF_DMA_MAX_DESCRIPTORS) : 0;

	return SDIF_ERROR_OK;
}

void sdif_set_dma(struct sdif_device *dev, bool enabled)
{
	dev->dma = enabled;
}

/* The product name field as a string, its first character in the top byte */
static void sdif_cid_name(const uint32_t cid[4], uint32_t start, uint32_t size,
			  char *name)
{
	const uint32_t count = size / 8;

	for (uint32_t i = 0; i < count; i++)
		name[i] = sdif_reg_bits(cid, start + 8 * (count - 1 - i), 8);
	name[count] = '\0';
}

void sdif_get_cid(const struct sdif_device *dev, struct sdif_cid *cid)
{
	const uint32_t *reg = dev->cid;
	uint32_t date;

	memset(cid, 0, sizeof(*cid));
	if (dev->version & SD_VERSION_SD) {
		cid->manufacturer = sdif_reg_bits(reg, SD_CID_MID);
		cid->oem = sdif_reg_bits(reg, SD_CID_OID);
		sdif_cid_name(reg, SD_CID_PNM, cid->name);
		cid->revision = sdif_reg_bits(reg, SD_CID_PRV);
		cid->serial = sdif_reg_bits(reg, SD_CID_PSN);
		/* The year from 2000 in the top 8 bits, then the month */
		date = sdif_reg_bits(reg, SD_CID_MDT);
		cid->year = 2000 + (date >> 4);
		cid->month = date & 0xF;
		return;
	}

	cid->manufacturer = sdif_reg_bits(reg, MMC_CID_MID);
	cid->oem = sdif_reg_bits(reg, MMC_CID_OID);
	sdif_cid_name(reg, MMC_CID_PNM, cid->name);
	cid->revision = sdif_reg_bits(reg, MMC_CID_PRV);
	cid->serial = sdif_reg_bits(reg, MMC_CID_PSN);
	/*
	 * The month, then the year from 1997 in 4 bits. MMC 4.41 and later,
	 * EXT_CSD_REV 5 on, count from 2013 for the years before 2010.
	 */
	date = sdif_reg_bits(reg, MMC_CID_MDT);
	cid->month = date >> 4;
	cid->year = 1997 + (date & 0xF);
	if (dev->ext_csd_rev >= 5 && cid->year < 2010)
		cid->year += 16;
}

bool sdif_is_card_inserted(enum sdif_host host)
{
	if (host >= SDIF_HOST__MAX)
		return false;

	return !!(sdhci_readl(host, SDHCI_PRESENT_STATE) & SDHCI_CARD_PRESENT);
}

static bool sdif_io_args_ok(uint8_t function, uint32_t addr)
{
	return function <= SDIO_MAX_FUNCTION && addr <= SDIO_MAX_ADDRESS;
}

int sdif_io_read_byte(const struct sdif_device *dev, uint8_t function,
		      uint32_t addr, uint8_t *value)
{
	if (!sdif_io_args_ok(function, addr))
		return SDIF_ERROR_ARGUMENT;

	return sdif_io_read(dev, function, addr, value);
}

int sdif_io_write_byte(const struct sdif_device *dev, uint8_t function,
		       uint32_t addr, uint8_t value)
{
	if (!sdif_io_args_ok(function, addr))
		return SDIF_ERROR_ARGUMENT;

	return sdif_io_write(dev, function, addr, value);
}

/* The command argument for a sector, in bytes on a byte addressed card */
static uint32_t sdif_sector_arg(const struct sdif_device *dev, uint32_t sector)
{
	if (dev->ocr & MMC_OCR_ACCESS_SECTOR)
		return sector;
	return sector * SDIF_SECTOR_SIZE;
}

/* An MMC takes CMD23, an SD card when its SCR says so */
static bool sdif_has_block_count(const struct sdif_device *dev)
{
	return !(dev->version & SD_VERSION_SD) || SD_SCR_CMD23(dev->scr);
}

/*
 * Up to sdif_max_blocks() sectors. Several start with CMD23, or end with
 * CMD12 on a card without it, even when the transfer failed. The eMMC always
 * needs CMD23: without it several blocks come still encrypted, as they are on
 * the chip, and no error says so.
 */
static int sdif_transfer_sectors(const struct sdif_device *dev, uint32_t sector,
				 uint32_t count, const struct mmc_data *data,
				 uint16_t single, uint16_t multiple)
{
	const bool stop = count > 1 && !sdif_has_block_count(dev);
	struct mmc_cmd cmd;
	int ret;

	if (count > 1 && !stop) {
		cmd.cmdidx = MMC_CMD_SET_BLOCK_COUNT;
		cmd.cmdarg = count;
		cmd.resp_type = MMC_RSP_R1;
		ret = sdif_send_cmd(dev, &cmd, nullptr);
		if (ret)
			return ret;
	}

	cmd.cmdidx = count > 1 ? multiple : single;
	cmd.cmdarg = sdif_sector_arg(dev, sector);
	cmd.resp_type = MMC_RSP_R1;

	if (sdif_dma_ok(dev, data->src)) {
		sdif_adma_fill(dev->dma_desc, data->src,
			       count * SDIF_SECTOR_SIZE);
		ret = sdif_send_cmd_dma(dev, &cmd, data, dev->dma_desc);
	} else {
		ret = sdif_send_cmd(dev, &cmd, data);
	}

	if (stop) {
		struct mmc_cmd stop_cmd = {
			.cmdidx = MMC_CMD_STOP_TRANSMISSION,
			.resp_type = MMC_RSP_R1B,
		};
		const int stop_ret = sdif_send_cmd(dev, &stop_cmd, nullptr);

		if (!ret)
			ret = stop_ret;
	}

	return ret;
}

static bool sdif_range_ok(const struct sdif_device *dev, uint32_t sector,
			  uint32_t count)
{
	return sector < dev->sectors && count <= dev->sectors - sector;
}

int sdif_read_sectors(const struct sdif_device *dev, uint32_t sector,
		      uint32_t count, void *buf)
{
	uint8_t *dest = buf;

	if (!count)
		return SDIF_ERROR_OK;
	if (!sdif_range_ok(dev, sector, count))
		return SDIF_ERROR_ARGUMENT;

	const uint32_t max = sdif_max_blocks(dev, dest);

	while (count) {
		const uint32_t n = min(count, max);
		const struct mmc_data data = {
			.dest = dest,
			.flags = MMC_DATA_READ,
			.blocks = n,
			.blocksize = SDIF_SECTOR_SIZE,
		};
		const int ret = sdif_transfer_sectors(
			dev, sector, n, &data, MMC_CMD_READ_SINGLE_BLOCK,
			MMC_CMD_READ_MULTIPLE_BLOCK);

		if (ret)
			return ret;
		sector += n;
		count -= n;
		dest += n * SDIF_SECTOR_SIZE;
	}

	return SDIF_ERROR_OK;
}

/* After a write, wait for the card to be back in transfer state */
static int sdif_mmc_wait_programmed(const struct sdif_device *dev)
{
	const uint32_t start = timer_get_us();
	uint32_t status;
	int ret;

	do {
		ret = sdif_mmc_send_status(dev, &status);
		if (ret)
			return ret;
		if (status & MMC_STATUS_ERRORS)
			return SDIF_ERROR_COMM;
		if ((status & MMC_STATUS_READY_FOR_DATA) &&
		    MMC_STATUS_STATE(status) == MMC_STATE_TRAN) {
			return 0;
		}
	} while (timer_get_us() - start < SDIF_PROGRAM_TIMEOUT_MS * 1000);

	return SDIF_ERROR_TIMEOUT;
}

int sdif_write_sectors(const struct sdif_device *dev, uint32_t sector,
		       uint32_t count, const void *buf)
{
	const uint8_t *src = buf;

	if (!count)
		return SDIF_ERROR_OK;
	if (!sdif_range_ok(dev, sector, count))
		return SDIF_ERROR_ARGUMENT;

	const uint32_t max = sdif_max_blocks(dev, src);

	while (count) {
		const uint32_t n = min(count, max);
		const struct mmc_data data = {
			.src = src,
			.flags = MMC_DATA_WRITE,
			.blocks = n,
			.blocksize = SDIF_SECTOR_SIZE,
		};
		int ret = sdif_transfer_sectors(dev, sector, n, &data,
						MMC_CMD_WRITE_SINGLE_BLOCK,
						MMC_CMD_WRITE_MULTIPLE_BLOCK);

		if (!ret)
			ret = sdif_mmc_wait_programmed(dev);
		if (ret)
			return ret;
		sector += n;
		count -= n;
		src += n * SDIF_SECTOR_SIZE;
	}

	return SDIF_ERROR_OK;
}

void sdif_power_off(enum sdif_host host)
{
	if (host >= SDIF_HOST__MAX)
		return;

	sdif_enable_card_clock(host, false);
	sdhci_writeb(host,
		     sdhci_readb(host, SDHCI_POWER_CONTROL) & ~SDHCI_POWER_ON,
		     SDHCI_POWER_CONTROL);
	if (sdif_slot(host)->set_power)
		sdif_slot(host)->set_power(false);
}

void sdif_set_card_detect_test(enum sdif_host host, bool enable, bool inserted)
{
	uint8_t ctrl;

	if (host >= SDIF_HOST__MAX)
		return;

	ctrl = sdhci_readb(host, SDHCI_HOST_CONTROL);
	ctrl &= ~(SDHCI_CTRL_CDTEST_EN | SDHCI_CTRL_CDTEST_INS);
	if (enable)
		ctrl |= SDHCI_CTRL_CDTEST_EN;
	if (enable && inserted)
		ctrl |= SDHCI_CTRL_CDTEST_INS;
	sdhci_writeb(host, ctrl, SDHCI_HOST_CONTROL);
}

static void sdif_detect_set_state(struct sdif_detect *detect,
				  enum sdif_detect_state state)
{
	detect->state = state;
	detect->since_us = timer_get_us();
}

/* The supply of the slot had time to turn off since the last card went */
static bool sdif_detect_slot_off(const struct sdif_detect *detect)
{
	return !sdif_slot(detect->host)->set_power || !detect->removed ||
	       timer_get_us() - detect->removed_us >=
		       SDIF_SLOT_POWER_OFF_MS * 1000;
}

void sdif_detect_init(struct sdif_detect *detect, enum sdif_host host)
{
	detect->host = host;
	detect->removed = false;
	detect->inserts = 0;
	sdif_detect_set_state(detect, sdif_is_card_inserted(host)
					      ? SDIF_CARD_INSERTED
					      : SDIF_CARD_EMPTY);
}

void sdif_detect_poll(struct sdif_detect *detect)
{
	const uint32_t state = sdhci_readl(detect->host, SDHCI_PRESENT_STATE);
	const bool present = state & SDHCI_CARD_PRESENT;

	/* The pin is still bouncing, look again later */
	if (!(state & SDHCI_CARD_STATE_STABLE))
		return;

	switch (detect->state) {
	case SDIF_CARD_EMPTY:
		if (present)
			sdif_detect_set_state(detect, SDIF_CARD_DEBOUNCE);
		break;
	case SDIF_CARD_DEBOUNCE:
		if (!present) {
			sdif_detect_set_state(detect, SDIF_CARD_EMPTY);
		} else if (timer_get_us() - detect->since_us >=
				   SDIF_DETECT_DEBOUNCE_MS * 1000 &&
			   sdif_detect_slot_off(detect)) {
			detect->inserts++;
			sdif_detect_set_state(detect, SDIF_CARD_INSERTED);
		}
		break;
	case SDIF_CARD_INSERTED:
		if (!present) {
			sdif_detect_set_state(detect, SDIF_CARD_EMPTY);
			detect->removed_us = detect->since_us;
			detect->removed = true;
		}
		break;
	}
}
