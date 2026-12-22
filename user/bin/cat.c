#include "user/user.h"

int main(void) {
	char line[128];
	u_puts("cat: type lines, 'quit' to exit\n");
	for (;;) {
		long n = sys_read(0, line, sizeof(line));
		if (n <= 0) {
			continue;
		}
		if (u_strncmp(line, "quit", 4) == 0 &&
			(n == 4 || line[4] == '\n')) {
			break;
		}
		u_puts("cat: ");
		sys_write(1, line, (unsigned long)n);
	}
	return 0;
}
