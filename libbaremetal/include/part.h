/* SPDX-License-Identifier: MIT */
#ifndef PART_H
#define PART_H

#include <stdint.h>
#include "utils.h"

/*
 * Every device uses 512 byte logical blocks. Block 0 is the master block,
 * which holds the partition table.
 */
#define PART_SECTOR_SIZE  512
#define PART_SECTOR_SHIFT 9
/* Most entries a table holds: 16 in an SCE master block, 4 in a DOS MBR */
#define PART_MAX_ENTRIES  16

enum part_format {
	PART_FORMAT_NONE = 0,
	/* The SCE master block, on the eMMC and the memory card */
	PART_FORMAT_SCE,
	/* A DOS MBR, its primary partitions */
	PART_FORMAT_DOS,
};

/* What an SCE partition holds */
enum part_code {
	PART_CODE_EMPTY = 0x00,
	PART_CODE_IDSTOR = 0x01,
	PART_CODE_SLOADER = 0x02,
	PART_CODE_OS = 0x03,
	PART_CODE_VSH = 0x04,
	PART_CODE_VSHDATA = 0x05,
	PART_CODE_VTRM = 0x06,
	PART_CODE_USER = 0x07,
	PART_CODE_USEREXT = 0x08,
	PART_CODE_GAMERO = 0x09,
	PART_CODE_GAMERW = 0x0A,
	PART_CODE_UPDATER = 0x0B,
	PART_CODE_SYSDATA = 0x0C,
	PART_CODE_MEDIAID = 0x0D,
	PART_CODE_PIDATA = 0x0E,
};

/* Partition types, the same byte in both tables */
#define PART_TYPE_EMPTY		 0x00
#define PART_TYPE_FAT12		 0x01
#define PART_TYPE_FAT16_SMALL	 0x04
#define PART_TYPE_EXTENDED	 0x05
#define PART_TYPE_FAT16		 0x06
#define PART_TYPE_EXFAT		 0x07 /* Or NTFS on a DOS table */
#define PART_TYPE_FAT32		 0x0B
#define PART_TYPE_FAT32_LBA	 0x0C
#define PART_TYPE_FAT16_LBA	 0x0E
#define PART_TYPE_EXTENDED_LBA	 0x0F
#define PART_TYPE_LINUX_SWAP	 0x82
#define PART_TYPE_LINUX		 0x83
#define PART_TYPE_EXTENDED_LINUX 0x85
#define PART_TYPE_RAW		 0xDA /* No file system */
#define PART_TYPE_GPT		 0xEE /* The protective entry of a GPT disk */

/* Entry flags: the active one of two copies in an SCE table, bootable on DOS */
#define PART_FLAG_ACTIVE   BIT(0)
#define PART_FLAG_BOOTABLE BIT(7)

struct part_entry {
	uint32_t start;	  /* First sector */
	uint32_t sectors; /* Length in sectors */
	uint8_t code;	  /* enum part_code, PART_CODE_EMPTY on a DOS table */
	uint8_t type;	  /* PART_TYPE_* */
	uint8_t flags;	  /* PART_FLAG_* */
	uint16_t acl;	  /* Access bits of an SCE partition, else 0 */
};

struct part_table {
	enum part_format format;
	/* The device size an SCE master block gives, else 0 */
	uint32_t sectors;
	/* Entries in use, in the order of the table */
	uint8_t count;
	struct part_entry entries[PART_MAX_ENTRIES];
};

enum part_fs {
	PART_FS_UNKNOWN = 0,
	PART_FS_FAT12,
	PART_FS_FAT16,
	PART_FS_FAT32,
	PART_FS_EXFAT,
	PART_FS_EXT,
};

/* Sectors from the start of a partition that part_probe_fs() looks at */
#define PART_FS_PROBE_SECTORS 3
/* The longest volume label, an ext label has 16 bytes */
#define PART_FS_LABEL_SIZE    16

struct part_fs_info {
	enum part_fs fs;
	uint32_t sectors;      /* The size the file system gives, up to 2 TiB */
	uint32_t cluster_size; /* In bytes, the block size on ext */
	/* Volume label without the trailing spaces, empty on exFAT */
	char label[PART_FS_LABEL_SIZE + 1];
};

/*
 * Read the partition table in the first sector of a device. Empty entries
 * are left out. Returns 0, or -1 with PART_FORMAT_NONE when the sector holds
 * neither table.
 */
[[nodiscard]] int part_read_table(const uint8_t sector[PART_SECTOR_SIZE],
				  struct part_table *table);
/* The mount name of an SCE partition, like os0 or ux0, or "?" */
const char *part_code_name(uint8_t code);
/* A short name for a partition type, like FAT16 or Linux, or "?" */
const char *part_type_name(uint8_t type);

/*
 * Find the file system at the start of a partition: FAT12, FAT16, FAT32,
 * exFAT and ext2, ext3 or ext4. FAT32 is told apart the way Linux does, by
 * the 16 bit FAT size of 0, FAT12 and FAT16 by their cluster count.
 * Returns 0, or -1 with PART_FS_UNKNOWN.
 */
int part_probe_fs(const uint8_t buf[PART_FS_PROBE_SECTORS * PART_SECTOR_SIZE],
		  struct part_fs_info *info);
/* A short name for a file system, like exFAT, or "?" */
const char *part_fs_name(enum part_fs fs);

#endif
