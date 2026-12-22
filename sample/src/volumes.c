/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <baremetal/msif.h>
#include "sample_log.h"
#include "volumes.h"

/* The longest file system description in the log */
#define VOLUMES_FS_TEXT_SIZE	80
/* Most root directory entries logged for a volume */
#define VOLUMES_DIR_MAX_ENTRIES 16
/* The FatFs drive the volumes are mounted on, one at a time */
#define VOLUMES_FAT_DRIVE	0
#define VOLUMES_FAT_PATH	"0:"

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
			 part_fs_name(fs->fs), fs->sectors / SECTORS_PER_MIB,
			 fs->cluster_size, fs->label[0] ? ", label " : "",
			 fs->label);
	}
	return ret;
}

/* Log the start of the root directory of the mounted volume */
static void list_root(void)
{
	DIR dir;
	FILINFO info;
	uint32_t entries = 0;
	const FRESULT res = f_opendir(&dir, VOLUMES_FAT_PATH "/");

	if (res) {
		LOG("    root directory: %d\n", res);
		return;
	}

	while (!f_readdir(&dir, &info) && info.fname[0]) {
		if (entries++ >= VOLUMES_DIR_MAX_ENTRIES)
			continue;
		if (info.fattrib & AM_DIR) {
			LOG("    %-10s %s/\n", "dir", info.fname);
		} else {
			LOG("    %10llu %s\n", (unsigned long long)info.fsize,
			    info.fname);
		}
	}
	if (entries > VOLUMES_DIR_MAX_ENTRIES) {
		LOG("    and %" PRIu32 " more\n",
		    entries - VOLUMES_DIR_MAX_ENTRIES);
	}
	f_closedir(&dir);
}

/*
 * Mount a FAT or exFAT volume with FatFs, and log its label, its free space
 * and the start of its root directory
 */
static void list_volume(const struct fat_disk *disk)
{
	FATFS fatfs;
	FATFS *mounted;
	char label[64];
	DWORD serial, free_clusters;
	FRESULT res;

	if (fat_attach(VOLUMES_FAT_DRIVE, disk) < 0) {
		LOG("    no FatFs drive %d\n", VOLUMES_FAT_DRIVE);
		return;
	}
	res = f_mount(&fatfs, VOLUMES_FAT_PATH, 1);
	if (res) {
		LOG("    mount failed: %d\n", res);
		fat_detach(VOLUMES_FAT_DRIVE);
		return;
	}

	if (f_getlabel(VOLUMES_FAT_PATH, label, &serial))
		label[0] = '\0';
	res = f_getfree(VOLUMES_FAT_PATH, &free_clusters, &mounted);
	if (res) {
		LOG("    label '%s', serial %08" PRIX32 ", free space: %d\n",
		    label, serial, res);
	} else {
		LOG("    label '%s', serial %08" PRIX32 ", %" PRIu32
		    " of %" PRIu32 " MiB free\n",
		    label, serial,
		    free_clusters * mounted->csize / SECTORS_PER_MIB,
		    (mounted->n_fatent - 2) * mounted->csize / SECTORS_PER_MIB);
	}

	list_root();

	f_unmount(VOLUMES_FAT_PATH);
	fat_detach(VOLUMES_FAT_DRIVE);
}

static bool fs_is_fat(enum part_fs fs)
{
	return fs == PART_FS_FAT12 || fs == PART_FS_FAT16 ||
	       fs == PART_FS_FAT32 || fs == PART_FS_EXFAT;
}

struct parts_result volumes_list(const char *name,
				 const struct fat_disk *device)
{
	struct parts_result res = {};
	struct part_table table;
	struct part_fs_info fs;
	char text[VOLUMES_FS_TEXT_SIZE];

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
		    e->sectors / SECTORS_PER_MIB, e->flags, e->acl, text);

		if (fs_is_fat(fs.fs)) {
			struct fat_disk volume = *device;

			volume.start = e->start;
			volume.sectors = e->sectors;
			list_volume(&volume);
		}
	}

	return res;
}

struct fat_disk volumes_sdif_disk(const struct sdif_device *dev)
{
	struct fat_disk disk;

	fat_disk_sdif(&disk, dev, 0, dev->sectors);
	disk.write = nullptr;
	return disk;
}

struct fat_disk volumes_usb_disk(struct usb_storage *storage)
{
	struct fat_disk disk;

	fat_disk_usb(&disk, storage, 0, storage->sectors);
	disk.write = nullptr;
	return disk;
}

void volumes_format(char *text, size_t size, const struct parts_result *parts,
		    bool present)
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
