#pragma once
#include <stdint.h>
#include <stddef.h>

long sys_write(long fd, const void *buf, unsigned long len);
long sys_read(long fd, void *buf, unsigned long len);
long sys_spawn(const char *name, char *const argv[]);
long sys_getpid(void);
void sys_exit(long code) __attribute__((noreturn));
long sys_open(const char *path, long flags);
long sys_readdir(long fd, void* buf, unsigned long len);
long sys_close(long fd);
long sys_clear(void);

size_t u_strlen(const char *s);
int u_strcmp(const char *a, const char *b);
int u_strncmp(const char *a, const char *b, size_t n);
void u_putc(char c);
void u_puts(const char *s);
void u_putdec(long value);
void u_clear(void);
