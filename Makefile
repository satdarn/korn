# ---------- Toolchain ----------
CC := gcc
LD := ld
AS := nasm
GRUB := grub-mkrescue

COMMON_CFLAGS := -I include -ffreestanding -fno-builtin -fno-stack-protector \
           -fno-pic -fno-pie -fno-asynchronous-unwind-tables \
           -mno-red-zone -mno-mmx -mno-sse -mno-sse2 \
           -Wall -Wextra -MMD -MP
KERNEL_CFLAGS := $(COMMON_CFLAGS) -c -mcmodel=kernel
USER_CFLAGS := $(COMMON_CFLAGS) -c -O2
ASFLAGS := -f elf64

KERNEL_LDFLAGS := -n -nostdlib -z max-page-size=0x1000 -T targets/x86_64/linker.ld
USER_LDFLAGS := -nostdlib -static --build-id=none \
           -z max-page-size=0x1000 -T targets/x86_64/user.ld

# ---------- Directories ----------
BUILD_DIR := build/x86_64
DIST_DIR := dist/x86_64
ISO_DIR := targets/x86_64/iso

# ---------- Kernel sources ----------
arch_asm_sources := $(shell find arch/x86_64 -name '*.asm')
arch_c_sources := $(shell find arch/x86_64 -name '*.c')
kernel_c_sources := $(shell find kernel -name '*.c')
lib_c_sources := $(shell find lib -name '*.c')

kernel_objects := \
	$(patsubst %.asm,$(BUILD_DIR)/%.o,$(arch_asm_sources)) \
	$(patsubst %.c,$(BUILD_DIR)/%.o,$(arch_c_sources)) \
	$(patsubst %.c,$(BUILD_DIR)/%.o,$(kernel_c_sources)) \
	$(patsubst %.c,$(BUILD_DIR)/%.o,$(lib_c_sources))

# ---------- Userspace ----------
user_programs := hello echo cat fault ush
user_common_objects := $(BUILD_DIR)/user/lib/crt0.o $(BUILD_DIR)/user/lib/lib.o
user_elfs := $(addprefix $(BUILD_DIR)/user/bin/,$(addsuffix .elf,$(user_programs)))
modules := $(BUILD_DIR)/testmod.bin $(user_elfs)

KERNEL_BIN := $(DIST_DIR)/kernel.bin

# ---------- Rules ----------
$(BUILD_DIR)/arch/%.o: arch/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) $< -o $@

$(BUILD_DIR)/arch/%.o: arch/%.asm
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/kernel/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) $< -o $@

$(BUILD_DIR)/lib/%.o: lib/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) $< -o $@

$(BUILD_DIR)/testmod.bin: user/testmod.asm
	@mkdir -p $(dir $@)
	$(AS) -f bin $< -o $@

$(BUILD_DIR)/user/bin/%.o: user/bin/%.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) $< -o $@

$(BUILD_DIR)/user/lib/%.o: user/lib/%.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) $< -o $@

$(BUILD_DIR)/user/%.o: user/%.asm
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/user/bin/%.elf: $(BUILD_DIR)/user/bin/%.o $(user_common_objects)
	$(LD) $(USER_LDFLAGS) -o $@ $< $(user_common_objects)

$(KERNEL_BIN): $(kernel_objects) targets/x86_64/linker.ld
	@mkdir -p $(DIST_DIR)
	$(LD) $(KERNEL_LDFLAGS) -o $@ $(kernel_objects)

# ---------- Targets ----------
.PHONY: all build-x86_64 clean
.SECONDARY:

all: build-x86_64

build-x86_64: $(KERNEL_BIN) $(modules)
	@mkdir -p $(ISO_DIR)/boot
	cp $(KERNEL_BIN) $(ISO_DIR)/boot/kernel.bin
	cp $(BUILD_DIR)/testmod.bin $(ISO_DIR)/boot/testmod.bin
	for p in $(user_programs); do cp $(BUILD_DIR)/user/bin/$$p.elf $(ISO_DIR)/boot/$$p.elf; done
	$(GRUB) /usr/lib/grub/i386-pc -o $(DIST_DIR)/kernel.iso $(ISO_DIR)

clean:
	rm -f $(ISO_DIR)/boot/kernel.bin $(ISO_DIR)/boot/testmod.bin
	for p in $(user_programs); do rm -f $(ISO_DIR)/boot/$$p.elf; done
	rm -rf build dist

-include $(shell find build -name '*.d' 2>/dev/null)
