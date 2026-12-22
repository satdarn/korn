#include "lib/string.h"
#include <stdint.h>

size_t strlen(const char *s) {
	size_t len = 0;
	while (*s != 0) {
		len++;
		s++;
	}
	return len;
}

int strcmp(const char *a, const char *b) {
	while (*a != 0 && *a == *b) {
		a++;
		b++;
	}
	return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
	while (n > 0) {
		uint8_t ca = (uint8_t)*a;
		uint8_t cb = (uint8_t)*b;
		if (ca != cb || ca == 0) {
			return (int)ca - (int)cb;
		}
		a++;
		b++;
		n--;
	}
	return 0;
}

char *strcpy(char *dst, const char *src) {
	char *d = dst;
	while ((*d++ = *src++) != 0) {
	}
	return dst;
}

char *strncpy(char *dst, const char *src, size_t n) {
	char *d = dst;
	while (n > 0 && *src != 0) {
		*d++ = *src++;
		n--;
	}
	while (n > 0) {
		*d++ = 0;
		n--;
	}
	return dst;
}

void *memcpy(void *dst, const void *src, size_t n) {
	uint8_t *d = (uint8_t *)dst;
	const uint8_t *s = (const uint8_t *)src;
	while (n > 0) {
		*d++ = *s++;
		n--;
	}
	return dst;
}

void *memset(void *dst, int value, size_t n) {
	uint8_t *d = (uint8_t *)dst;
	uint8_t v = (uint8_t)value;
	while (n > 0) {
		*d++ = v;
		n--;
	}
	return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
	const uint8_t *pa = (const uint8_t *)a;
	const uint8_t *pb = (const uint8_t *)b;
	while (n > 0) {
		if (*pa != *pb) {
			return (int)*pa - (int)*pb;
		}
		pa++;
		pb++;
		n--;
	}
	return 0;
}

void *memmove(void *dst, const void *src, size_t n) {
	uint8_t *d = (uint8_t *)dst;
	const uint8_t *s = (const uint8_t *)src;
	if (d < s) {
		while (n > 0) {
			*d++ = *s++;
			n--;
		}
	} else if (d > s) {
		d += n;
		s += n;
		while (n > 0) {
			*--d = *--s;
			n--;
		}
	}
	return dst;
}
