#include "user/user.h"

#define CAT_BUF_SIZE 256

int main(int argc, char **argv) {
	if (argc < 2) {
		u_puts("usage: cat <file>...\n");
		return 1;
	}

	int status = 0;
	for (int i = 1; i < argc; i++) {
		long fd = sys_open(argv[i], 0);
		if (fd < 0) {
			u_puts("cat: cannot open ");
			u_puts(argv[i]);
			u_putc('\n');
			status = 1;
			continue;
		}

		char buf[CAT_BUF_SIZE];
		long n;
		while ((n = sys_read(fd, buf, sizeof(buf))) > 0) {
			long off = 0;
			while (off < n) {
				long written = sys_write(1, buf + off, (unsigned long)(n - off));
				if (written <= 0) {
					u_puts("cat: write failed\n");
					status = 1;
					break;
				}
				off += written;
			}
			if (off < n)
				break;
		}
		if (n < 0) {
			u_puts("cat: read failed\n");
			status = 1;
		}
		sys_close(fd);
	}
	return status;
}
