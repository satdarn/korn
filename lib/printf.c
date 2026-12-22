#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include "lib/stdio.h"
#include "kernel/console.h"

struct sink {
	void (*putc)(void *ctx, char c);
	void *ctx;
	int count;
};

static void sink_char(struct sink *s, char c) {
	s->putc(s->ctx, c);
	s->count++;
}

static void sink_str(struct sink *s, const char *str) {
	if (str == NULL) {
		str = "(null)";
	}
	while (*str) {
		sink_char(s, *str++);
	}
}

static void sink_uint(struct sink *s, uint64_t value, unsigned base, int upper,
		      int width, char pad, int left) {
	static const char lower_digits[] = "0123456789abcdef";
	static const char upper_digits[] = "0123456789ABCDEF";
	const char *digits = upper ? upper_digits : lower_digits;
	char tmp[64];
	int len = 0;

	if (value == 0) {
		tmp[len++] = '0';
	}
	while (value > 0) {
		tmp[len++] = digits[value % base];
		value /= base;
	}

	int padding = width - len;
	if (!left) {
		while (padding-- > 0) {
			sink_char(s, pad);
		}
	}
	while (len > 0) {
		sink_char(s, tmp[--len]);
	}
	if (left) {
		while (padding-- > 0) {
			sink_char(s, ' ');
		}
	}
}

static int format(struct sink *s, const char *fmt, va_list ap) {
	while (*fmt) {
		if (*fmt != '%') {
			sink_char(s, *fmt++);
			continue;
		}
		fmt++;

		int left = 0;
		int zero = 0;
		while (*fmt == '-' || *fmt == '0') {
			if (*fmt == '-') left = 1;
			if (*fmt == '0') zero = 1;
			fmt++;
		}

		int width = 0;
		while (*fmt >= '0' && *fmt <= '9') {
			width = width * 10 + (*fmt++ - '0');
		}

		int longs = 0;
		while (*fmt == 'l') {
			longs++;
			fmt++;
		}
		if (*fmt == 'z') { /* size_t is 64-bit here */
			longs = 1;
			fmt++;
		}

		char pad = (zero && !left) ? '0' : ' ';

		switch (*fmt) {
		case 'c':
			sink_char(s, (char)va_arg(ap, int));
			break;
		case 's':
			sink_str(s, va_arg(ap, const char *));
			break;
		case 'd':
		case 'i': {
			int64_t value = (longs >= 2) ? va_arg(ap, long long) :
					(longs == 1) ? va_arg(ap, long) :
						       va_arg(ap, int);
			uint64_t magnitude;
			if (value < 0) {
				sink_char(s, '-');
				magnitude = (uint64_t)(-(value + 1)) + 1;
			} else {
				magnitude = (uint64_t)value;
			}
			sink_uint(s, magnitude, 10, 0, width, pad, left);
			break;
		}
		case 'u': {
			uint64_t value = (longs >= 2) ? va_arg(ap, unsigned long long) :
					(longs == 1) ? va_arg(ap, unsigned long) :
						       va_arg(ap, unsigned int);
			sink_uint(s, value, 10, 0, width, pad, left);
			break;
		}
		case 'x':
		case 'X': {
			uint64_t value = (longs >= 2) ? va_arg(ap, unsigned long long) :
					(longs == 1) ? va_arg(ap, unsigned long) :
						       va_arg(ap, unsigned int);
			sink_uint(s, value, 16, *fmt == 'X', width, pad, left);
			break;
		}
		case 'p': {
			uint64_t value = (uint64_t)(uintptr_t)va_arg(ap, void *);
			sink_char(s, '0');
			sink_char(s, 'x');
			sink_uint(s, value, 16, 0, width, pad, left);
			break;
		}
		case '%':
			sink_char(s, '%');
			break;
		default:
			sink_char(s, '%');
			if (*fmt) {
				sink_char(s, *fmt);
			}
			break;
		}
		if (*fmt) {
			fmt++;
		}
	}
	return s->count;
}

struct buffer_sink {
	char *buf;
	size_t size;
	size_t pos;
};

static void buffer_putc(void *ctx, char c) {
	struct buffer_sink *b = ctx;
	if (b->pos + 1 < b->size) {
		b->buf[b->pos] = c;
	}
	b->pos++;
}

static void console_sink(void *ctx, char c) {
	(void)ctx;
	console_putc(c);
}

int vprintf(const char *fmt, va_list ap) {
	struct sink s = { console_sink, NULL, 0 };
	return format(&s, fmt, ap);
}

int printf(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	int n = vprintf(fmt, ap);
	va_end(ap);
	return n;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
	struct buffer_sink b = { buf, size, 0 };
	struct sink s = { buffer_putc, &b, 0 };
	int n = format(&s, fmt, ap);
	if (size > 0) {
		buf[b.pos < size ? b.pos : size - 1] = '\0';
	}
	return n;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	return n;
}
