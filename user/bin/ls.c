#include "user/user.h"

int main(int argc, char **argv) {
	const char *path = (argc > 1) ? argv[1] : "/";
	long fd = sys_open(path, 0);
	if (fd < 0) {
		u_puts("ls: cannot open ");
		u_puts(path);
		u_putc('\n');
		return 1;
	}

	char name[256];
	long n;
	while ((n = sys_readdir(fd, name, sizeof(name))) > 0) {
		u_puts(name);
		u_putc('\n');
	}

	int rc = 0;
	if (n < 0) {
		u_puts("ls: not a directory\n");
		rc = 1;
	}
	sys_close(fd);
	return rc;
}
