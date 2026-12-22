#include "user/user.h"

int main(int argc, char **argv) {
	(void)argc;
	(void)argv;
	u_puts("hello from ring3\n");
	return 0;
}
