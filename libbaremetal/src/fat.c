/* SPDX-License-Identifier: MIT */
#include "fat.h"
#include "diskio.h"
#include "msif.h"
#include "syscon.h"

/* Most sectors one memory card transfer moves */
#define FAT_MSIF_MAX_SECTORS 65535

/* FAT dates count years from 1980, in 7 bits */
#define FAT_YEAR_FIRST 1980
#define FAT_YEAR_LAST  2107
/* 1980-01-01 00:00, for a clock that is not set */
#define FAT_TIME_NONE  ((1U << 21) | (1U << 16))

/*
 * The disks by drive number. FatFs calls the disk functions with the drive
 * number alone, so this is the one place that can map it to a disk.
 */
static const struct fat_disk *fat_disks[FF_VOLUMES];

static int fat_sdif_read(const void *ctx, uint32_t sector, uint32_t count,
			 void *buf)
{
	return sdif_read_sectors(ctx, sector, count, buf);
}

static int fat_sdif_write(const void *ctx, uint32_t sector, uint32_t count,
			  const void *buf)
{
	return sdif_write_sectors(ctx, sector, count, buf);
}

void fat_disk_sdif(struct fat_disk *disk, const struct sdif_device *dev,
		   uint32_t start, uint32_t sectors)
{
	*disk = (struct fat_disk){
		.read = fat_sdif_read,
		.write = fat_sdif_write,
		.ctx = dev,
		.start = start,
		.sectors = sectors,
	};
}

static int fat_msif_read(const void *ctx, uint32_t sector, uint32_t count,
			 void *buf)
{
	uint8_t *ptr = buf;

	while (count) {
		const uint32_t n = count < FAT_MSIF_MAX_SECTORS
					   ? count
					   : FAT_MSIF_MAX_SECTORS;
		const int ret = msif_read_sectors(ctx, sector, n, ptr);

		if (ret)
			return ret;
		sector += n;
		count -= n;
		ptr += n * MSIF_SECTOR_SIZE;
	}
	return 0;
}

static int fat_msif_write(const void *ctx, uint32_t sector, uint32_t count,
			  const void *buf)
{
	const uint8_t *ptr = buf;

	while (count) {
		const uint32_t n = count < FAT_MSIF_MAX_SECTORS
					   ? count
					   : FAT_MSIF_MAX_SECTORS;
		const int ret = msif_write_sectors(ctx, sector, n, ptr);

		if (ret)
			return ret;
		sector += n;
		count -= n;
		ptr += n * MSIF_SECTOR_SIZE;
	}
	return 0;
}

void fat_disk_msif(struct fat_disk *disk, const struct msif_device *dev,
		   uint32_t start, uint32_t sectors)
{
	*disk = (struct fat_disk){
		.read = fat_msif_read,
		.write = fat_msif_write,
		.ctx = dev,
		.start = start,
		.sectors = sectors,
	};
}

/* The caller gave the device without const, see fat_disk_usb() */
static struct usb_storage *fat_usb_storage(const void *ctx)
{
	return (struct usb_storage *)ctx;
}

static int fat_usb_read(const void *ctx, uint32_t sector, uint32_t count,
			void *buf)
{
	return usb_storage_read(fat_usb_storage(ctx), sector, count, buf);
}

static int fat_usb_write(const void *ctx, uint32_t sector, uint32_t count,
			 const void *buf)
{
	return usb_storage_write(fat_usb_storage(ctx), sector, count, buf);
}

static int fat_usb_sync(const void *ctx)
{
	return usb_storage_flush(fat_usb_storage(ctx));
}

/* cppcheck-suppress constParameterPointer */
void fat_disk_usb(struct fat_disk *disk, struct usb_storage *storage,
		  uint32_t start, uint32_t sectors)
{
	*disk = (struct fat_disk){
		.read = fat_usb_read,
		.write = fat_usb_write,
		.sync = fat_usb_sync,
		.ctx = storage,
		.start = start,
		.sectors = sectors,
	};
}

int fat_attach(uint8_t drive, const struct fat_disk *disk)
{
	if (drive >= FF_VOLUMES)
		return -1;

	fat_disks[drive] = disk;
	return 0;
}

void fat_detach(uint8_t drive)
{
	if (drive < FF_VOLUMES)
		fat_disks[drive] = nullptr;
}

static const struct fat_disk *fat_get_disk(BYTE drive)
{
	return drive < FF_VOLUMES ? fat_disks[drive] : nullptr;
}

static bool fat_range_ok(const struct fat_disk *disk, LBA_t sector, UINT count)
{
	return sector < disk->sectors && count <= disk->sectors - sector;
}

/* The disk functions FatFs calls, see diskio.h */
DSTATUS disk_status(BYTE pdrv)
{
	const struct fat_disk *disk = fat_get_disk(pdrv);

	if (!disk)
		return STA_NOINIT;
	return disk->write ? 0 : STA_PROTECT;
}

DSTATUS disk_initialize(BYTE pdrv)
{
	return disk_status(pdrv);
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	const struct fat_disk *disk = fat_get_disk(pdrv);

	if (!disk)
		return RES_NOTRDY;
	if (!fat_range_ok(disk, sector, count))
		return RES_PARERR;

	return disk->read(disk->ctx, disk->start + sector, count, buff)
		       ? RES_ERROR
		       : RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	const struct fat_disk *disk = fat_get_disk(pdrv);

	if (!disk)
		return RES_NOTRDY;
	if (!disk->write)
		return RES_WRPRT;
	if (!fat_range_ok(disk, sector, count))
		return RES_PARERR;

	return disk->write(disk->ctx, disk->start + sector, count, buff)
		       ? RES_ERROR
		       : RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
	const struct fat_disk *disk = fat_get_disk(pdrv);

	if (!disk)
		return RES_NOTRDY;

	switch (cmd) {
	case CTRL_SYNC:
		return disk->sync && disk->sync(disk->ctx) ? RES_ERROR : RES_OK;
	case GET_SECTOR_COUNT:
		*(LBA_t *)buff = disk->sectors;
		return RES_OK;
	/* The erase block in sectors, unknown */
	case GET_BLOCK_SIZE:
		*(DWORD *)buff = 1;
		return RES_OK;
	default:
		return RES_PARERR;
	}
}

/*
 * The time FatFs stamps files with. FAT keeps local time but the clock has
 * no time zone, so this is UTC.
 */
DWORD get_fattime(void)
{
	struct syscon_rtc_date date;
	uint64_t time_us;

	if (syscon_rtc_get_time(&time_us) < 0)
		return FAT_TIME_NONE;

	syscon_rtc_to_date(time_us, &date);
	if (date.year < FAT_YEAR_FIRST || date.year > FAT_YEAR_LAST)
		return FAT_TIME_NONE;

	return (DWORD)(date.year - FAT_YEAR_FIRST) << 25 |
	       (DWORD)date.month << 21 | (DWORD)date.day << 16 |
	       (DWORD)date.hour << 11 | (DWORD)date.minute << 5 |
	       date.second / 2;
}
