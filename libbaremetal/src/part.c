/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "part.h"

/* Both tables end with the boot signature */
#define PART_SIGNATURE_OFFSET 510
#define PART_SIGNATURE	      0xAA55

/*
 * The SCE master block: a magic, a version, the device size in sectors and
 * 16 entries of 17 bytes packed one after the other
 */
#define PART_SCE_MAGIC	       "Sony Computer Entertainment Inc."
#define PART_SCE_MAGIC_SIZE    32
#define PART_SCE_SECTORS       0x24
#define PART_SCE_ENTRIES       0x50
#define PART_SCE_ENTRY_SIZE    17
#define PART_SCE_ENTRY_COUNT   16
#define PART_SCE_ENTRY_START   0x00
#define PART_SCE_ENTRY_SECTORS 0x04
#define PART_SCE_ENTRY_CODE    0x08
#define PART_SCE_ENTRY_TYPE    0x09
#define PART_SCE_ENTRY_FLAGS   0x0A
#define PART_SCE_ENTRY_ACL     0x0B

/* The DOS MBR: 4 entries of 16 bytes */
#define PART_DOS_ENTRIES       0x1BE
#define PART_DOS_ENTRY_SIZE    16
#define PART_DOS_ENTRY_COUNT   4
#define PART_DOS_ENTRY_FLAGS   0x00
#define PART_DOS_ENTRY_TYPE    0x04
#define PART_DOS_ENTRY_START   0x08
#define PART_DOS_ENTRY_SECTORS 0x0C

/* FAT boot sector: a jump, then the BIOS parameter block */
#define PART_FAT_JUMP_SHORT	     0xEB
#define PART_FAT_JUMP_NEAR	     0xE9
#define PART_FAT_BYTES_PER_SECTOR    0x0B
#define PART_FAT_SECTORS_PER_CLUSTER 0x0D
#define PART_FAT_RESERVED_SECTORS    0x0E
#define PART_FAT_NUM_FATS	     0x10
#define PART_FAT_ROOT_ENTRIES	     0x11
#define PART_FAT_TOTAL_SECTORS_16    0x13
#define PART_FAT_SECTORS_PER_FAT_16  0x16
#define PART_FAT_TOTAL_SECTORS_32    0x20
#define PART_FAT_SECTORS_PER_FAT_32  0x24
#define PART_FAT_LABEL_16	     0x2B
#define PART_FAT_LABEL_32	     0x47
#define PART_FAT_LABEL_SIZE	     11
#define PART_FAT_NO_LABEL	     "NO NAME"
#define PART_FAT_DIR_ENTRY_SIZE	     32
/* Sectors of 512 bytes to 4 KiB */
#define PART_FAT_SECTOR_SIZE_MIN     512
#define PART_FAT_SECTOR_SIZE_MAX     4096
/* Cluster counts below these are FAT12, then FAT16 */
#define PART_FAT12_MAX_CLUSTERS	     4085
#define PART_FAT16_MAX_CLUSTERS	     65525

/* exFAT boot sector */
#define PART_EXFAT_NAME			     "EXFAT   "
#define PART_EXFAT_NAME_OFFSET		     3
#define PART_EXFAT_VOLUME_LENGTH	     0x48
#define PART_EXFAT_BYTES_PER_SECTOR_SHIFT    0x6C
#define PART_EXFAT_SECTORS_PER_CLUSTER_SHIFT 0x6D
/* Sectors of 512 bytes to 4 KiB, clusters up to 32 MiB */
#define PART_EXFAT_SECTOR_SHIFT_MIN	     9
#define PART_EXFAT_SECTOR_SHIFT_MAX	     12
#define PART_EXFAT_CLUSTER_SHIFT_MAX	     25

/* ext superblock, 1024 bytes into the partition */
#define PART_EXT_SUPERBLOCK		1024
#define PART_EXT_BLOCKS_COUNT		0x04
#define PART_EXT_LOG_BLOCK_SIZE		0x18
#define PART_EXT_MAGIC_OFFSET		0x38
#define PART_EXT_MAGIC			0xEF53
#define PART_EXT_FEATURE_INCOMPAT	0x60
#define PART_EXT_VOLUME_NAME		0x78
#define PART_EXT_BLOCKS_COUNT_HI	0x150
#define PART_EXT_FEATURE_INCOMPAT_64BIT BIT(7)
/* Blocks of 1 KiB shifted left by the log block size, up to 64 KiB */
#define PART_EXT_BLOCK_SHIFT_MIN	10
#define PART_EXT_BLOCK_SIZE_MIN		(1U << PART_EXT_BLOCK_SHIFT_MIN)
#define PART_EXT_LOG_BLOCK_SIZE_MAX	6

/*
 * The tables pack their fields, so read them a byte at a time, as
 * le_u32_load() does
 */
static uint64_t part_le_u64_load(const uint8_t *p)
{
	return le_u32_load(p) | (uint64_t)le_u32_load(p + 4) << 32;
}

static uint32_t sectors_cap(uint64_t sectors)
{
	return sectors > UINT32_MAX ? UINT32_MAX : (uint32_t)sectors;
}

static int part_probe_fat(const uint8_t *buf, struct part_fs_info *info);

static void part_read_sce(const uint8_t *sector, struct part_table *table)
{
	table->format = PART_FORMAT_SCE;
	table->sectors = le_u32_load(sector + PART_SCE_SECTORS);

	for (int i = 0; i < PART_SCE_ENTRY_COUNT; i++) {
		const uint8_t *e =
			sector + PART_SCE_ENTRIES + i * PART_SCE_ENTRY_SIZE;
		const struct part_entry entry = {
			.start = le_u32_load(e + PART_SCE_ENTRY_START),
			.sectors = le_u32_load(e + PART_SCE_ENTRY_SECTORS),
			.code = e[PART_SCE_ENTRY_CODE],
			.type = e[PART_SCE_ENTRY_TYPE],
			.flags = e[PART_SCE_ENTRY_FLAGS],
			.acl = le_u16_load(e + PART_SCE_ENTRY_ACL),
		};

		if (entry.code != PART_CODE_EMPTY && entry.sectors)
			table->entries[table->count++] = entry;
	}
}

static void part_read_dos(const uint8_t *sector, struct part_table *table)
{
	table->format = PART_FORMAT_DOS;

	for (int i = 0; i < PART_DOS_ENTRY_COUNT; i++) {
		const uint8_t *e =
			sector + PART_DOS_ENTRIES + i * PART_DOS_ENTRY_SIZE;
		const struct part_entry entry = {
			.start = le_u32_load(e + PART_DOS_ENTRY_START),
			.sectors = le_u32_load(e + PART_DOS_ENTRY_SECTORS),
			.type = e[PART_DOS_ENTRY_TYPE],
			.flags = e[PART_DOS_ENTRY_FLAGS],
		};

		if (entry.type != PART_TYPE_EMPTY && entry.sectors)
			table->entries[table->count++] = entry;
	}
}

/*
 * A FAT or exFAT boot sector also ends with the signature. Each flag byte of
 * a DOS table is 0 or bootable.
 */
static bool part_dos_flags_ok(const uint8_t *sector)
{
	for (int i = 0; i < PART_DOS_ENTRY_COUNT; i++) {
		const uint8_t flags =
			sector[PART_DOS_ENTRIES + i * PART_DOS_ENTRY_SIZE +
			       PART_DOS_ENTRY_FLAGS];

		if (flags & ~PART_FLAG_BOOTABLE)
			return false;
	}
	return true;
}

int part_read_table(const uint8_t sector[PART_SECTOR_SIZE],
		    struct part_table *table)
{
	memset(table, 0, sizeof(*table));

	if (le_u16_load(sector + PART_SIGNATURE_OFFSET) != PART_SIGNATURE)
		return -1;

	if (!memcmp(sector, PART_SCE_MAGIC, PART_SCE_MAGIC_SIZE)) {
		part_read_sce(sector, table);
		return 0;
	}

	/* A volume without a table starts with its boot sector */
	struct part_fs_info fs;

	if (!memcmp(sector + PART_EXFAT_NAME_OFFSET, PART_EXFAT_NAME,
		    sizeof(PART_EXFAT_NAME) - 1) ||
	    !part_probe_fat(sector, &fs) || !part_dos_flags_ok(sector)) {
		return -1;
	}

	part_read_dos(sector, table);
	return 0;
}

const char *part_code_name(uint8_t code)
{
	static const char *const names[] = {
		[PART_CODE_IDSTOR] = "idstor",	 [PART_CODE_SLOADER] = "slb2",
		[PART_CODE_OS] = "os0",		 [PART_CODE_VSH] = "vs0",
		[PART_CODE_VSHDATA] = "vd0",	 [PART_CODE_VTRM] = "tm0",
		[PART_CODE_USER] = "ur0",	 [PART_CODE_USEREXT] = "ux0",
		[PART_CODE_GAMERO] = "gro0",	 [PART_CODE_GAMERW] = "grw0",
		[PART_CODE_UPDATER] = "ud0",	 [PART_CODE_SYSDATA] = "sa0",
		[PART_CODE_MEDIAID] = "mediaid", [PART_CODE_PIDATA] = "pd0",
	};

	if (code < ARRAY_SIZE(names) && names[code])
		return names[code];
	return "?";
}

const char *part_type_name(uint8_t type)
{
	switch (type) {
	case PART_TYPE_FAT12:
		return "FAT12";
	case PART_TYPE_FAT16_SMALL:
	case PART_TYPE_FAT16:
	case PART_TYPE_FAT16_LBA:
		return "FAT16";
	case PART_TYPE_EXTENDED:
	case PART_TYPE_EXTENDED_LBA:
	case PART_TYPE_EXTENDED_LINUX:
		return "extended";
	case PART_TYPE_EXFAT:
		return "exFAT";
	case PART_TYPE_FAT32:
	case PART_TYPE_FAT32_LBA:
		return "FAT32";
	case PART_TYPE_LINUX_SWAP:
		return "Linux swap";
	case PART_TYPE_LINUX:
		return "Linux";
	case PART_TYPE_RAW:
		return "raw";
	case PART_TYPE_GPT:
		return "GPT";
	default:
		return "?";
	}
}

/* Copy a label padded with spaces and end it */
static void part_copy_label(char *label, const uint8_t *src, uint32_t size)
{
	memcpy(label, src, size);
	label[size] = '\0';
	for (uint32_t i = size; i > 0 && (label[i - 1] == ' ' || !label[i - 1]);
	     i--) {
		label[i - 1] = '\0';
	}
}

static int part_probe_exfat(const uint8_t *buf, struct part_fs_info *info)
{
	const uint8_t sector_shift = buf[PART_EXFAT_BYTES_PER_SECTOR_SHIFT];
	const uint8_t cluster_shift = buf[PART_EXFAT_SECTORS_PER_CLUSTER_SHIFT];

	if (sector_shift < PART_EXFAT_SECTOR_SHIFT_MIN ||
	    sector_shift > PART_EXFAT_SECTOR_SHIFT_MAX ||
	    sector_shift + cluster_shift > PART_EXFAT_CLUSTER_SHIFT_MAX) {
		return -1;
	}

	info->fs = PART_FS_EXFAT;
	info->sectors =
		sectors_cap(part_le_u64_load(buf + PART_EXFAT_VOLUME_LENGTH)
			    << (sector_shift - PART_SECTOR_SHIFT));
	info->cluster_size = 1U << (sector_shift + cluster_shift);
	return 0;
}

static int part_probe_fat(const uint8_t *buf, struct part_fs_info *info)
{
	const uint16_t sector_size =
		le_u16_load(buf + PART_FAT_BYTES_PER_SECTOR);
	const uint8_t cluster_sectors = buf[PART_FAT_SECTORS_PER_CLUSTER];
	const uint16_t reserved = le_u16_load(buf + PART_FAT_RESERVED_SECTORS);
	const uint8_t fats = buf[PART_FAT_NUM_FATS];
	const uint16_t root_entries = le_u16_load(buf + PART_FAT_ROOT_ENTRIES);
	uint32_t total = le_u16_load(buf + PART_FAT_TOTAL_SECTORS_16);
	const bool fat32 = !le_u16_load(buf + PART_FAT_SECTORS_PER_FAT_16);
	const uint32_t fat_sectors =
		fat32 ? le_u32_load(buf + PART_FAT_SECTORS_PER_FAT_32)
		      : le_u16_load(buf + PART_FAT_SECTORS_PER_FAT_16);

	if ((buf[0] != PART_FAT_JUMP_SHORT && buf[0] != PART_FAT_JUMP_NEAR) ||
	    sector_size < PART_FAT_SECTOR_SIZE_MIN ||
	    sector_size > PART_FAT_SECTOR_SIZE_MAX ||
	    (sector_size & (sector_size - 1)) || !cluster_sectors ||
	    (cluster_sectors & (cluster_sectors - 1)) || !reserved || !fats) {
		return -1;
	}

	if (!total)
		total = le_u32_load(buf + PART_FAT_TOTAL_SECTORS_32);

	const uint32_t root_sectors =
		(root_entries * PART_FAT_DIR_ENTRY_SIZE + sector_size - 1) /
		sector_size;
	const uint64_t meta =
		reserved + (uint64_t)fats * fat_sectors + root_sectors;

	if (!total || meta >= total)
		return -1;

	const uint32_t clusters = (total - (uint32_t)meta) / cluster_sectors;

	/* FAT32 has no 16 bit FAT size, the others differ in cluster count */
	if (fat32)
		info->fs = PART_FS_FAT32;
	else if (clusters < PART_FAT12_MAX_CLUSTERS)
		info->fs = PART_FS_FAT12;
	else if (clusters < PART_FAT16_MAX_CLUSTERS)
		info->fs = PART_FS_FAT16;
	else
		info->fs = PART_FS_FAT32;

	info->sectors =
		sectors_cap((uint64_t)total * (sector_size / PART_SECTOR_SIZE));
	info->cluster_size = (uint32_t)cluster_sectors * sector_size;
	part_copy_label(info->label,
			buf + (info->fs == PART_FS_FAT32 ? PART_FAT_LABEL_32
							 : PART_FAT_LABEL_16),
			PART_FAT_LABEL_SIZE);
	/* What format tools write when the volume has no label */
	if (!memcmp(info->label, PART_FAT_NO_LABEL, sizeof(PART_FAT_NO_LABEL)))
		info->label[0] = '\0';
	return 0;
}

static int part_probe_ext(const uint8_t *buf, struct part_fs_info *info)
{
	const uint8_t *sb = buf + PART_EXT_SUPERBLOCK;
	const uint32_t log_block = le_u32_load(sb + PART_EXT_LOG_BLOCK_SIZE);
	uint64_t blocks = le_u32_load(sb + PART_EXT_BLOCKS_COUNT);

	if (le_u16_load(sb + PART_EXT_MAGIC_OFFSET) != PART_EXT_MAGIC ||
	    log_block > PART_EXT_LOG_BLOCK_SIZE_MAX) {
		return -1;
	}

	if (le_u32_load(sb + PART_EXT_FEATURE_INCOMPAT) &
	    PART_EXT_FEATURE_INCOMPAT_64BIT) {
		blocks |= (uint64_t)le_u32_load(sb + PART_EXT_BLOCKS_COUNT_HI)
			  << 32;
	}

	info->fs = PART_FS_EXT;
	info->cluster_size = PART_EXT_BLOCK_SIZE_MIN << log_block;
	info->sectors = sectors_cap(blocks << (PART_EXT_BLOCK_SHIFT_MIN +
					       log_block - PART_SECTOR_SHIFT));
	part_copy_label(info->label, sb + PART_EXT_VOLUME_NAME,
			PART_FS_LABEL_SIZE);
	return 0;
}

int part_probe_fs(const uint8_t buf[PART_FS_PROBE_SECTORS * PART_SECTOR_SIZE],
		  struct part_fs_info *info)
{
	memset(info, 0, sizeof(*info));

	if (!part_probe_ext(buf, info))
		return 0;

	if (le_u16_load(buf + PART_SIGNATURE_OFFSET) != PART_SIGNATURE)
		return -1;

	if (!memcmp(buf + PART_EXFAT_NAME_OFFSET, PART_EXFAT_NAME,
		    sizeof(PART_EXFAT_NAME) - 1)) {
		return part_probe_exfat(buf, info);
	}

	if (!part_probe_fat(buf, info))
		return 0;

	memset(info, 0, sizeof(*info));
	return -1;
}

const char *part_fs_name(enum part_fs fs)
{
	switch (fs) {
	case PART_FS_FAT12:
		return "FAT12";
	case PART_FS_FAT16:
		return "FAT16";
	case PART_FS_FAT32:
		return "FAT32";
	case PART_FS_EXFAT:
		return "exFAT";
	case PART_FS_EXT:
		return "ext";
	default:
		return "?";
	}
}
