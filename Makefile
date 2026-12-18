# ==================================================
# myebpf - Raspberry Pi 4B Bare Metal
# ==================================================

# Toolchain
CC      := clang
LD      := ld.lld
OBJCOPY := llvm-objcopy

# Target
TARGET := aarch64-none-elf
CPU    := cortex-a72

# Directories
BUILD_DIR    := build
SRC_DIR      := src
PLATFORM_DIR := platform/rpi4
INCLUDE_DIR  := include

# Output
ELF := $(BUILD_DIR)/kernel.elf
IMG := $(BUILD_DIR)/kernel8.img

# Linker script
LINKER_SCRIPT := $(PLATFORM_DIR)/linker.ld

# Compiler flags
ARCH_FLAGS := --target=$(TARGET) \
              -mcpu=$(CPU) \
              -mgeneral-regs-only

CPPFLAGS := -I$(INCLUDE_DIR) \
            -I$(SRC_DIR) \
            -I$(PLATFORM_DIR)

CFLAGS := $(ARCH_FLAGS) \
          -std=c17 \
          -ffreestanding \
          -fno-stack-protector \
          -Wall \
          -Wextra \
          -O2 \
          -g

ASFLAGS := $(ARCH_FLAGS) -g

LDFLAGS := -T $(LINKER_SCRIPT)

# Source files
C_SRCS := $(wildcard $(SRC_DIR)/*.c) \
          $(wildcard $(SRC_DIR)/*/*.c) \
          $(wildcard $(PLATFORM_DIR)/*.c)

ASM_SRCS := $(wildcard $(SRC_DIR)/*/*.S) \
            $(wildcard $(PLATFORM_DIR)/*.S)

# Object files
C_OBJS   := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRCS))
ASM_OBJS := $(patsubst %.S,$(BUILD_DIR)/%.o,$(ASM_SRCS))

OBJS := $(C_OBJS) $(ASM_OBJS)
DEPS := $(OBJS:.o=.d)

# ==================================================
# Build rules
# ==================================================

.PHONY: all clean rebuild objects

all: $(IMG)

objects: $(OBJS)

# Compile C
$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	@echo "[CC] $<"
	@$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

# Compile Assembly
$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(@D)
	@echo "[AS] $<"
	@$(CC) $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c $< -o $@

# Link ELF
$(ELF): $(OBJS) $(LINKER_SCRIPT)
	@mkdir -p $(@D)
	@echo "[LD] $@"
	@$(LD) $(LDFLAGS) $(OBJS) -o $@

# Generate raw binary
$(IMG): $(ELF)
	@echo "[OBJCOPY] $@"
	@$(OBJCOPY) -O binary $< $@
	@echo "[OK] Build completed."

# Clean
clean:
	@rm -rf $(BUILD_DIR)
	@echo "[CLEAN] Done."

# Rebuild
rebuild:
	@$(MAKE) clean
	@$(MAKE) all

# Header dependencies
-include $(DEPS)