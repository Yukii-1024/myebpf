# ==================================================
# myebpf - Raspberry Pi 4B Bare Metal
# ==================================================

# Toolchain
CC      := clang
LD      := ld.lld
OBJCOPY := llvm-objcopy
NM      := llvm-nm
HOST_CC ?= cc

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

# MM tests and freestanding checks
MM_SRCS := $(wildcard $(SRC_DIR)/mm/*.c)
MM_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(MM_SRCS))
MM_TEST := $(BUILD_DIR)/tests/mm_test
MM_WARNINGS := -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes
HOST_CFLAGS ?= -O2 -g

# ==================================================
# Build rules
# ==================================================

.PHONY: all clean rebuild objects test-mm check-mm

all: $(IMG)

objects: $(OBJS)

$(MM_OBJS): CFLAGS += $(MM_WARNINGS)
$(MM_OBJS): Makefile

# Only the Linux test executable uses the host memory backend.
test-mm: $(MM_TEST)
	@$<

$(MM_TEST): tests/mm_test.c $(MM_SRCS) $(wildcard $(SRC_DIR)/mm/*.h) Makefile
	@mkdir -p $(@D)
	@echo "[HOST_CC] $@"
	@$(HOST_CC) -std=c17 -I$(SRC_DIR) -Wall -Wextra $(MM_WARNINGS) $(HOST_CFLAGS) $(filter %.c,$^) -o $@

# Resolve PMM/VMM references without a startup file or platform linker script.
check-mm: $(BUILD_DIR)/mm.o
	@set -e; undefined="$$($(NM) --undefined-only $<)"; \
	if [ -n "$$undefined" ]; then echo "$$undefined"; exit 1; fi
	@echo "[OK] $(TARGET) MM has no undefined symbols."

$(BUILD_DIR)/mm.o: $(MM_OBJS)
	@$(LD) -r $^ -o $@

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
