#include <stdint.h>
#include <stddef.h>
#include "user/user.h"
#include "abi/syscall.h"

static long syscall1(long nr, long a) {
	long ret;
	__asm__ volatile("int $0x80"
			 : "=a"(ret)
			 : "a"(nr), "D"(a)
			 : "memory");
	return ret;
}
static long syscall2(long nr, long a, long b) {
	long ret;
	__asm__ volatile("int $0x80"
			 : "=a"(ret)
			 : "a"(nr), "D"(a), "S"(b)
			 : "memory");
	return ret;
}

static long syscall3(long nr, long a, long b, long c) {
	long ret;
	__asm__ volatile("int $0x80"
			 : "=a"(ret)
			 : "a"(nr), "D"(a), "S"(b), "d"(c)
			 : "memory");
	return ret;
}

long sys_write(long fd, const void *buf, unsigned long len) {
	return syscall3(SYS_write, fd, (long)buf, (long)len);
}

long sys_read(long fd, void *buf, unsigned long len) {
	return syscall3(SYS_read, fd, (long)buf, (long)len);
}

long sys_spawn(const char *name, char *const argv[]) {
	return syscall2(SYS_spawn, (long)name, (long)argv);
}

long sys_getpid(void) {
	return syscall2(SYS_getpid, 0, 0);
}

void sys_exit(long code) {
	syscall2(SYS_exit, code, 0);
	for (;;) {
		__asm__ volatile("hlt");
	}
}

long sys_open(const char *path, long flags){
	return syscall2(SYS_open, (long)path, (long)flags);
}

long sys_readdir(long fd, void* buf, unsigned long len) {
	return syscall3(SYS_readdir, (long)fd, (long)buf, (long)len);
}
long sys_close(long fd) {
	return syscall1(SYS_close, (long)fd);
}

long sys_clear(void) {
	return syscall2(SYS_clear, 0, 0);
}

void u_clear(void) {
	sys_clear();
}

size_t u_strlen(const char *s) {
	size_t n = 0;
	while (s[n] != '\0') {
		n++;
	}
	return n;
}

int u_strcmp(const char *a, const char *b) {
	while (*a != '\0' && *a == *b) {
		a++;
		b++;
	}
	return (unsigned char)*a - (unsigned char)*b;
}

int u_strncmp(const char *a, const char *b, size_t n) {
	for (size_t i = 0; i < n; i++) {
		if (a[i] != b[i] || a[i] == '\0') {
			return (unsigned char)a[i] - (unsigned char)b[i];
		}
	}
	return 0;
}

void u_putc(char c) {
	sys_write(1, &c, 1);
}

void u_puts(const char *s) {
	sys_write(1, s, u_strlen(s));
}

void u_putdec(long value) {
	char buf[24];
	size_t i = 0;
	unsigned long v;
	if (value < 0) {
		u_putc('-');
		v = (unsigned long)(-(value + 1)) + 1;
	} else {
		v = (unsigned long)value;
	}
	if (v == 0) {
		buf[i++] = '0';
	}
	while (v > 0) {
		buf[i++] = (char)('0' + (v % 10));
		v /= 10;
	}
	while (i > 0) {
		u_putc(buf[--i]);
	}
}
