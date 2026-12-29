#include "user/user.h"

#define LINE_MAX 128
#define MAX_ARGS 10

static int split(char *line, char *argv[], int max) {
	int argc = 0;
	char *p = line;
	while (*p != '\0' && argc < max) {
		while (*p == ' ' || *p == '\t') {
			p++;
		}
		if (*p == '\0') {
			break;
		}
		argv[argc++] = p;
		while (*p != '\0' && *p != ' ' && *p != '\t') {
			p++;
		}
		if (*p != '\0') {
			*p++ = '\0';
		}
	}
	return argc;
}

int main(int argc, char **argv) {
	(void)argc;
	(void)argv;
	char line[LINE_MAX];
	char *args[MAX_ARGS + 1];

	u_puts("ush: korn userspace shell (type 'help')\n");
	for (;;) {
		u_puts("ush> ");
		long n = sys_read(0, line, sizeof(line));
		if (n <= 0) {
			continue;
		}
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) {
			line[--n] = '\0';
		}
		int nargs = split(line, args, MAX_ARGS);
		if (nargs == 0) {
			continue;
		}
		args[nargs] = 0;
		if (u_strcmp(args[0], "exit") == 0 || u_strcmp(args[0], "quit") == 0) {
			return 0;
		}
		if (u_strcmp(args[0], "help") == 0) {
			u_puts("builtins: help, clear, exit\n");
			u_puts("programs: hello, echo, cat, clear, ls, fault, ush\n");
			continue;
		}
		if (u_strcmp(args[0], "clear") == 0) {
			u_clear();
			continue;
		}
		long ret = sys_spawn(args[0], args);
		if (ret < 0) {
			u_puts("ush: cannot run ");
			u_puts(args[0]);
			u_putc('\n');
		} else if (ret != 0) {
			u_puts("ush: ");
			u_puts(args[0]);
			u_puts(" exited ");
			u_putdec(ret);
			u_putc('\n');
		}
	}
}
