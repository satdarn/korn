#include <stddef.h>
#include <stdint.h>
#include "lib/bool.h"
#include "arch/x86_64/keyboard.h"
#include "arch/x86_64/cpu.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/ps2.h"
#include "arch/x86_64/pic.h"

#define KEYBOARD_EXTENDED_SCAN_CODE 0xE0
#define KEYBOARD_QUEUE_SIZE 64

static struct KeyboardEvent keyboard_queue[KEYBOARD_QUEUE_SIZE];
static volatile uint32_t keyboard_queue_head = 0;
static volatile uint32_t keyboard_queue_tail = 0;

static bool is_extended = false;
static bool last_was_down = false;
static bool last_extended = false;
static uint16_t last_code = 0xFFFF;
static uint8_t modifier_state = 0;

static char letter(char lower, bool shift, bool caps) {
	bool upper = (shift != 0) ^ (caps != 0);
	return upper ? (char)(lower - 'a' + 'A') : lower;
}

static char scan_code_ascii(uint8_t code, bool extended, uint8_t modifiers) {
	bool shift = (modifiers & KEYBOARD_MODIFIER_SHIFT) != 0;
	bool caps = (modifiers & KEYBOARD_MODIFIER_CAPS_LOCK) != 0;

	if (extended) {
		switch (code) {
		case KEY_CODE_EXT_KEYPAD_ENTER:
			return '\n';
		case KEY_CODE_EXT_KEYPAD_SLASH:
			return '/';
		default:
			return '\0';
		}
	}
	switch (code) {
	/* letters */
	case KEY_CODE_A:
		return letter('a', shift, caps);
	case KEY_CODE_B:
		return letter('b', shift, caps);
	case KEY_CODE_C:
		return letter('c', shift, caps);
	case KEY_CODE_D:
		return letter('d', shift, caps);
	case KEY_CODE_E:
		return letter('e', shift, caps);
	case KEY_CODE_F:
		return letter('f', shift, caps);
	case KEY_CODE_G:
		return letter('g', shift, caps);
	case KEY_CODE_H:
		return letter('h', shift, caps);
	case KEY_CODE_I:
		return letter('i', shift, caps);
	case KEY_CODE_J:
		return letter('j', shift, caps);
	case KEY_CODE_K:
		return letter('k', shift, caps);
	case KEY_CODE_L:
		return letter('l', shift, caps);
	case KEY_CODE_M:
		return letter('m', shift, caps);
	case KEY_CODE_N:
		return letter('n', shift, caps);
	case KEY_CODE_O:
		return letter('o', shift, caps);
	case KEY_CODE_P:
		return letter('p', shift, caps);
	case KEY_CODE_Q:
		return letter('q', shift, caps);
	case KEY_CODE_R:
		return letter('r', shift, caps);
	case KEY_CODE_S:
		return letter('s', shift, caps);
	case KEY_CODE_T:
		return letter('t', shift, caps);
	case KEY_CODE_U:
		return letter('u', shift, caps);
	case KEY_CODE_V:
		return letter('v', shift, caps);
	case KEY_CODE_W:
		return letter('w', shift, caps);
	case KEY_CODE_X:
		return letter('x', shift, caps);
	case KEY_CODE_Y:
		return letter('y', shift, caps);
	case KEY_CODE_Z:
		return letter('z', shift, caps);

	/* number row */
	case KEY_CODE_1:
		return shift ? '!' : '1';
	case KEY_CODE_2:
		return shift ? '@' : '2';
	case KEY_CODE_3:
		return shift ? '#' : '3';
	case KEY_CODE_4:
		return shift ? '$' : '4';
	case KEY_CODE_5:
		return shift ? '%' : '5';
	case KEY_CODE_6:
		return shift ? '^' : '6';
	case KEY_CODE_7:
		return shift ? '&' : '7';
	case KEY_CODE_8:
		return shift ? '*' : '8';
	case KEY_CODE_9:
		return shift ? '(' : '9';
	case KEY_CODE_0:
		return shift ? ')' : '0';

	/* punctuation */
	case KEY_CODE_MINUS:
		return shift ? '_' : '-';
	case KEY_CODE_EQUAL:
		return shift ? '+' : '=';
	case KEY_CODE_LEFT_BRACKET:
		return shift ? '{' : '[';
	case KEY_CODE_RIGHT_BRACKET:
		return shift ? '}' : ']';
	case KEY_CODE_BACKSLASH:
		return shift ? '|' : '\\';
	case KEY_CODE_SEMICOLON:
		return shift ? ':' : ';';
	case KEY_CODE_APOSTROPHE:
		return shift ? '"' : '\'';
	case KEY_CODE_GRAVE:
		return shift ? '~' : '`';
	case KEY_CODE_COMMA:
		return shift ? '<' : ',';
	case KEY_CODE_DOT:
		return shift ? '>' : '.';
	case KEY_CODE_SLASH:
		return shift ? '?' : '/';

	/* whitespace / control */
	case KEY_CODE_SPACE:
		return ' ';
	case KEY_CODE_TAB:
		return '\t';
	case KEY_CODE_ENTER:
		return '\n';

	default:
		return '\0';
	}
}

static void update_modifiers(uint8_t code, bool extended, uint8_t type) {
	bool down = (type == KEYBOARD_EVENT_TYPE_DOWN);
	uint8_t bit = 0;

	if (extended) {
		switch (code) {
		case KEY_CODE_EXT_RIGHT_CTRL: {
			bit = KEYBOARD_MODIFIER_CTRL;
			break;
		}
		case KEY_CODE_EXT_RIGHT_ALT: {
			bit = KEYBOARD_MODIFIER_ALT;
			break;
		}
		case KEY_CODE_EXT_LEFT_META:
		case KEY_CODE_EXT_RIGHT_META: {
			bit = KEYBOARD_MODIFIER_META;
			break;
		}
		}
	} else {
		switch (code) {
		case KEY_CODE_LEFT_SHIFT:
		case KEY_CODE_RIGHT_SHIFT: {
			bit = KEYBOARD_MODIFIER_SHIFT;
			break;
		}
		case KEY_CODE_LEFT_CTRL: {
			bit = KEYBOARD_MODIFIER_CTRL;
			break;
		}
		case KEY_CODE_LEFT_ALT: {
			bit = KEYBOARD_MODIFIER_ALT;
			break;
		}
		case KEY_CODE_CAPS_LOCK: {
			if (down) {
				modifier_state ^= KEYBOARD_MODIFIER_CAPS_LOCK;
			}
			return;
		}
		case KEY_CODE_NUM_LOCK: {
			if (down) {
				modifier_state ^= KEYBOARD_MODIFIER_NUM_LOCK;
			}
			return;
		}
		case KEY_CODE_SCROLL_LOCK: {
			if (down) {
				modifier_state ^= KEYBOARD_MODIFIER_SCROLL_LOCK;
			}
			return;
		}
		default:
			return;
		}
	}
	if (down) {
		modifier_state |= bit;
	} else {
		modifier_state &= (uint8_t)~bit;
	}
}

void keyboard_handler() {
	uint8_t scan_code = ps2_read_scan_code();

	if (scan_code == KEYBOARD_EXTENDED_SCAN_CODE) {
		is_extended = true;
		return;
	}
	uint8_t code = scan_code & 0x7F;
	bool extended = is_extended;
	uint8_t type = scan_code & 0x80 ?
					   KEYBOARD_EVENT_TYPE_UP :
					   KEYBOARD_EVENT_TYPE_DOWN;
	is_extended = false;
	update_modifiers(code, extended, type);
	bool repeat = (type == KEYBOARD_EVENT_TYPE_DOWN) &&
				  last_was_down && (code == last_code) && (extended == last_extended);

	last_code = code;
	last_extended = extended;
	last_was_down = (type == KEYBOARD_EVENT_TYPE_DOWN);


	struct KeyboardEvent event;
	event.code = code;
	event.type = type;
	event.modifiers = modifier_state;
	event.ascii = scan_code_ascii(code, extended, modifier_state);
	event.extended = extended;
	event.repeat = repeat;

	uint32_t next = (keyboard_queue_head + 1) % KEYBOARD_QUEUE_SIZE;
	if (next != keyboard_queue_tail) {
		keyboard_queue[keyboard_queue_head] = event;
		keyboard_queue_head = next;
	}
}

static void keyboard_irq(struct InterruptFrame *frame) {
	(void)frame;
	keyboard_handler();
}

void keyboard_init() {
	irq_register(1, keyboard_irq);
	pic_unmask(1);
}

bool keyboard_pop_event(struct KeyboardEvent *event) {
	uint64_t flags = cpu_irq_save();
	bool ok = false;
	if (keyboard_queue_tail != keyboard_queue_head) {
		*event = keyboard_queue[keyboard_queue_tail];
		keyboard_queue_tail = (keyboard_queue_tail + 1) % KEYBOARD_QUEUE_SIZE;
		ok = true;
	}
	cpu_irq_restore(flags);
	return ok;
}

void keyboard_wait_event(struct KeyboardEvent *event) {
	uint64_t flags = cpu_irq_save();
	for (;;) {
		if (keyboard_queue_tail != keyboard_queue_head) {
			*event = keyboard_queue[keyboard_queue_tail];
			keyboard_queue_tail = (keyboard_queue_tail + 1) % KEYBOARD_QUEUE_SIZE;
			break;
		}
		/* Atomically enable interrupts and sleep until the next IRQ. */
		cpu_wait_irq();
	}
	cpu_irq_restore(flags);
}

