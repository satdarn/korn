#pragma once
#include <stdint.h>
#include "lib/bool.h"
enum {
	KEYBOARD_EVENT_TYPE_DOWN = 0,
	KEYBOARD_EVENT_TYPE_UP = 1,
};
enum {
	KEYBOARD_MODIFIER_SHIFT = 1 << 0,
	KEYBOARD_MODIFIER_CTRL = 1 << 1,
	KEYBOARD_MODIFIER_ALT = 1 << 2,
	KEYBOARD_MODIFIER_META = 1 << 3,
	KEYBOARD_MODIFIER_CAPS_LOCK = 1 << 4,
	KEYBOARD_MODIFIER_NUM_LOCK = 1 << 5,
	KEYBOARD_MODIFIER_SCROLL_LOCK = 1 << 6,
};

struct KeyboardEvent {
	uint16_t code;
	uint8_t type;
	uint8_t modifiers;
	char ascii;
	bool extended;
	bool repeat;
};

#define KEY_CODE_A 0x1E
#define KEY_CODE_B 0x30
#define KEY_CODE_C 0x2E
#define KEY_CODE_D 0x20
#define KEY_CODE_E 0x12
#define KEY_CODE_F 0x21
#define KEY_CODE_G 0x22
#define KEY_CODE_H 0x23
#define KEY_CODE_I 0x17
#define KEY_CODE_J 0x24
#define KEY_CODE_K 0x25
#define KEY_CODE_L 0x26
#define KEY_CODE_M 0x32
#define KEY_CODE_N 0x31
#define KEY_CODE_O 0x18
#define KEY_CODE_P 0x19
#define KEY_CODE_Q 0x10
#define KEY_CODE_R 0x13
#define KEY_CODE_S 0x1F
#define KEY_CODE_T 0x14
#define KEY_CODE_U 0x16
#define KEY_CODE_V 0x2F
#define KEY_CODE_W 0x11
#define KEY_CODE_X 0x2D
#define KEY_CODE_Y 0x15
#define KEY_CODE_Z 0x2C
#define KEY_CODE_SPACE 0x39
#define KEY_CODE_ENTER 0x1C
#define KEY_CODE_BACKSPACE 0x0E

#define KEY_CODE_0 0x0B
#define KEY_CODE_1 0x02
#define KEY_CODE_2 0x03
#define KEY_CODE_3 0x04
#define KEY_CODE_4 0x05
#define KEY_CODE_5 0x06
#define KEY_CODE_6 0x07
#define KEY_CODE_7 0x08
#define KEY_CODE_8 0x09
#define KEY_CODE_9 0x0A

// modifiers
#define KEY_CODE_LEFT_CTRL 0x1D
#define KEY_CODE_LEFT_SHIFT 0x2A
#define KEY_CODE_RIGHT_SHIFT 0x36
#define KEY_CODE_LEFT_ALT 0x38
#define KEY_CODE_CAPS_LOCK 0x3A
#define KEY_CODE_NUM_LOCK 0x45
#define KEY_CODE_SCROLL_LOCK 0x46

// punctuation / control
#define KEY_CODE_ESCAPE 0x01
#define KEY_CODE_TAB 0x0F
#define KEY_CODE_MINUS 0x0C
#define KEY_CODE_EQUAL 0x0D
#define KEY_CODE_LEFT_BRACKET 0x1A
#define KEY_CODE_RIGHT_BRACKET 0x1B
#define KEY_CODE_BACKSLASH 0x2B
#define KEY_CODE_SEMICOLON 0x27
#define KEY_CODE_APOSTROPHE 0x28
#define KEY_CODE_GRAVE 0x29
#define KEY_CODE_COMMA 0x33
#define KEY_CODE_DOT 0x34
#define KEY_CODE_SLASH 0x35

// extended (0xE0-prefixed) codes
#define KEY_CODE_EXT_RIGHT_CTRL 0x1D
#define KEY_CODE_EXT_KEYPAD_ENTER 0x1C
#define KEY_CODE_EXT_KEYPAD_SLASH 0x35
#define KEY_CODE_EXT_RIGHT_ALT 0x38
#define KEY_CODE_EXT_LEFT_META 0x5B
#define KEY_CODE_EXT_RIGHT_META 0x5C

#define KEY_CODE_EXT_UP 0x48
#define KEY_CODE_EXT_DOWN 0x50
#define KEY_CODE_EXT_LEFT 0x4B
#define KEY_CODE_EXT_RIGHT 0x4D
#define KEY_CODE_EXT_HOME 0x47
#define KEY_CODE_EXT_END 0x4F
#define KEY_CODE_EXT_DELETE 0x53

void keyboard_init();
bool keyboard_pop_event(struct KeyboardEvent *event);
void keyboard_wait_event(struct KeyboardEvent *event);
