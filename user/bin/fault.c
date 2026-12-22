#include "user/user.h"

int main(void) {
	u_puts("fault: writing to NULL...\n");
	*(volatile int *)0 = 42;
	u_puts("fault: survived?!\n");
	return 1;
}
