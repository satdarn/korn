#pragma once
#include <stddef.h>
#include <stdint.h>
#include "lib/bool.h"

#define TAR_BLOCK 512
#define PATH_BUF 257 /* prefix(155) + "/" + name(100) + NUL */
#define RAMDISK_MAX_FILE 64

struct ramdisk_file {
	char path[PATH_BUF];
	const uint8_t *data;
	uint64_t size;
	bool is_dir;
};

struct tar_member {
	uint8_t name[PATH_BUF]; /* prefix + "/" + name, or just name */
	uint8_t linkname[101];
	uint8_t uname[33];
	uint8_t gname[33];
	uint64_t size;
	uint32_t mode, uid, gid, dmaj, dmin;
	uint64_t mtime;
	uint64_t chksum;
	uint8_t typeflag;
	uint64_t header_offset;
	uint64_t data_offset;
	uint64_t next_offset;
	bool checksum_ok;
};
struct tar_ctx {
	const uint8_t *buf;
	uint64_t len;
	uint64_t offset;
};
// Offset	Size	Description
// 0		100		File name
// 100		8		File mode
// 108		8		Owner's numeric user ID
// 116		8		Group's numeric user ID
// 124		12		File size in bytes (octal base)
// 136		12		Last modification time in numeric Unix time format (octal)
// 148		8		Checksum for header record
// 156		1		Type flag
// 157		100		Name of linked file
// 257		6		UStar indicator "ustar" then NUL
// 263		2		UStar version "00"
// 265		32		Owner user name
// 297		32		Owner group name
// 329		8		Device major number
// 337		8		Device minor number
// 345		155		Filename prefix

int ramdisk_init(void);
struct ramdisk_file *ramdisk_find(const char *path);
size_t ramdisk_count(void);
struct ramdisk_file *ramdisk_entry(size_t index);
