#include <stdint.h>
#include "lib/bool.h"
#include "lib/stdio.h"
#include "lib/string.h"
#include "kernel/ramdisk.h"
#include "kernel/multiboot2.h"
#include "arch/x86_64/memlayout.h"

static struct ramdisk_file files[RAMDISK_MAX_FILE];
static uint64_t file_count;

static int tar_next(struct tar_ctx *ctx, struct tar_member *m);

static bool parse_octal(const uint8_t *p, size_t n, uint64_t *out) {
	size_t i = 0;
	while (i < n && p[i] == ' ')
		i++;
	uint64_t v = 0;
	while (i < n && p[i] >= '0' && p[i] <= '7') {
		if (v > (UINT64_MAX >> 3))
			return false;
		v = (v << 3) | (uint64_t)(p[i] - '0');
		i++;
	}
	while (i < n && (p[i] == ' ' || p[i] == '\0'))
		i++;
	if (i != n)
		return false;
	*out = v;
	return true;
}

static void copy_text(uint8_t *dst, uint64_t dsz, const uint8_t *src, uint64_t n) {
	if (dsz == 0)
		return;
	uint64_t i = 0;
	while (i + 1 < dsz && i < n && src[i]) {
		dst[i] = (uint8_t)src[i];
		i++;
	}
	dst[i] = '\0';
}

static bool valid_type(uint8_t t) {
	return t == '0' || t == '5'; /* regular file or directory */
}

static bool verify_checksum(const uint8_t *header, uint64_t stored) {
	uint64_t sum = 0;
	for (int i = 0; i < TAR_BLOCK; i++) {
		uint8_t b = (i >= 148 && i < 156) ? (uint8_t)' ' : header[i];
		sum += b;
	}
	return sum == stored;
}

static struct ramdisk_file *ramdisk_find_or_add_dir(const char *path) {
	struct ramdisk_file *existing = ramdisk_find(path);
	if (existing)
		return existing->is_dir ? existing : NULL;
	size_t len = strlen(path);
	if (len == 0 || len + 1 > PATH_BUF)
		return NULL;
	if (file_count >= RAMDISK_MAX_FILE)
		return NULL;
	struct ramdisk_file *new_dir = &files[file_count++];
	memset(new_dir, 0, sizeof(*new_dir));
	memcpy(new_dir->path, path, len + 1);
	new_dir->is_dir = true;
	return new_dir;
}

static bool ramdisk_ensure_parent_dir(const char *path) {
	char tmp[PATH_BUF];
	size_t len = strlen(path);
	if (len + 1 > PATH_BUF)
		return false;
	memcpy(tmp, path, len + 1);
	for (size_t i = 1; i < len; i++) {
		if (tmp[i] != '/')
			continue;
		tmp[i] = '\0';
		if (ramdisk_find_or_add_dir(tmp) == NULL) {
			return false;
		}
		tmp[i] = '/';
	}
	return true;
}

static bool normalize_path(const uint8_t *name, char *out, size_t out_sz) {
	size_t len = strlen((const char *)name);
	if (len == 0)
		return false;
	size_t lead = (name[0] == '/') ? 0 : 1;
	if (lead + len + 1 > out_sz)
		return false;
	if (lead)
		out[0] = '/';
	memcpy(out + lead, name, len + 1);
	size_t total = lead + len;
	while (total > 1 && out[total - 1] == '/')
		out[--total] = '\0';
	return true;
}

int ramdisk_init(void) {
	const struct mb2_tag_module *mod = find_module("initrd");
	if (mod == NULL) {
		printf("ramdisk: initrd not found\n");
		return -1;
	}
	if (mod->mod_end <= mod->mod_start) {
		printf("ramdisk: empty module\n");
		return -1;
	}
	uint64_t size = (uint64_t)(mod->mod_end - mod->mod_start);
	const uint8_t *buf = (const uint8_t *)PHYS_TO_VIRT(mod->mod_start);
	struct tar_ctx ctx;
	memset(&ctx, 0, sizeof(ctx));
	memset(&files, 0, sizeof(files));
	file_count = 0;
	ctx.buf = buf;
	ctx.len = size;
	if (ramdisk_find_or_add_dir("/") == NULL)
		return -1;
	struct tar_member m;
	for (;;) {
		int rc = tar_next(&ctx, &m);
		if (rc == 0)
			break;
		if (rc < 0) {
			printf("ramdisk: malformed archive\n");
			goto fail;
		}
		if (m.typeflag == '0') {
			char path[PATH_BUF];
			if (!normalize_path(m.name, path, PATH_BUF))
				continue;
			if (file_count >= RAMDISK_MAX_FILE) {
				printf("ramdisk: table full\n");
				break;
			}
			if (!ramdisk_ensure_parent_dir(path)) {
				goto fail;
			}
			if (ramdisk_find(path) != NULL)
				continue; /* duplicate entry */
			struct ramdisk_file *f = &files[file_count++];
			memset(f, 0, sizeof(*f));
			memcpy(f->path, path, strlen(path) + 1);
			f->data = buf + m.data_offset;
			f->size = m.size;
			f->is_dir = false;
		} else if (m.typeflag == '5') {
			char path[PATH_BUF];
			if (!normalize_path(m.name, path, PATH_BUF))
				continue;
			if (!ramdisk_ensure_parent_dir(path))
				goto fail;
			if (!ramdisk_find_or_add_dir(path))
				goto fail;
		}
	}
	return 0;
fail:
	memset(&files, 0, sizeof(files));
	file_count = 0;
	return -1;
}

static int tar_next(struct tar_ctx *ctx, struct tar_member *m) {
	if (ctx->offset > ctx->len || ctx->len - ctx->offset < TAR_BLOCK)
		return -1;

	const uint8_t *header = ctx->buf + ctx->offset;
	bool zero = true;

	for (int i = 0; i < TAR_BLOCK; i++) {
		if (header[i]) {
			zero = false;
			break;
		}
	}
	if (zero)
		return 0;

	if (memcmp(header + 257, "ustar\0", 6) != 0 ||
		header[263] != '0' || header[264] != '0') {
		// version and magic incorrect
		return -1;
	}

	uint64_t mode, uid, gid, size, mtime, chksum, dmaj, dmin;
	bool ok = true;
	ok &= parse_octal(header + 100, 8, &mode);
	ok &= parse_octal(header + 108, 8, &uid);
	ok &= parse_octal(header + 116, 8, &gid);
	ok &= parse_octal(header + 124, 12, &size);
	ok &= parse_octal(header + 136, 12, &mtime);
	ok &= parse_octal(header + 148, 8, &chksum);
	ok &= parse_octal(header + 329, 8, &dmaj);
	ok &= parse_octal(header + 337, 8, &dmin);
	if (!ok)
		return -1;

	uint8_t type = header[156] ? header[156] : '0';
	if (!valid_type(type))
		return -1;

	memset(m, 0, sizeof(*m));

	uint8_t name[101], prefix[156];
	copy_text(name, sizeof(name), header + 0, 100);
	copy_text(prefix, sizeof(prefix), header + 345, 155);
	int name_len;
	if (prefix[0])
		name_len = snprintf((char *)m->name, sizeof(m->name), "%s/%s", prefix, name);
	else
		name_len = snprintf((char *)m->name, sizeof(m->name), "%s", name);
	if (name_len < 0 || (size_t)name_len >= sizeof(m->name))
		return -1;

	copy_text(m->linkname, sizeof(m->linkname), header + 157, 100);
	copy_text(m->uname, sizeof(m->uname), header + 256, 32);
	copy_text(m->gname, sizeof(m->gname), header + 297, 32);

	m->mode = (uint32_t)mode;
	m->uid = (uint32_t)uid;
	m->gid = (uint32_t)gid;
	m->size = (uint64_t)size;
	m->mtime = (uint64_t)mtime;
	m->chksum = (uint64_t)chksum;
	m->dmaj = (uint64_t)dmaj;
	m->dmin = (uint64_t)dmin;
	m->typeflag = type;
	m->checksum_ok = verify_checksum(header, chksum);
	m->header_offset = ctx->offset;
	m->data_offset = ctx->offset + TAR_BLOCK;

	if (!m->checksum_ok)
		return -1;

	if (m->data_offset > ctx->len || size > ctx->len - m->data_offset)
		return -1;
	if (size > (uint64_t)SIZE_MAX - (TAR_BLOCK - 1))
		return -1;
	uint64_t padded = ((size + TAR_BLOCK - 1) / TAR_BLOCK) * TAR_BLOCK;
	if (padded > ctx->len - m->data_offset)
		return -1;
	m->next_offset = m->data_offset + padded;
	ctx->offset = m->next_offset;
	return 1;
}

struct ramdisk_file *ramdisk_find(const char *path) {
	for (uint64_t i = 0; i < file_count; i++) {
		if (strcmp(path, files[i].path) != 0) {
			continue;
		}
		return &files[i];
	}
	return NULL;
}
size_t ramdisk_count(void) {
	return file_count;
}
struct ramdisk_file *ramdisk_entry(uint64_t index) {
	if (index >= file_count)
		return NULL;
	return &files[index];
}
