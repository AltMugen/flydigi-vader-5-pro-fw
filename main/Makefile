# Main MCU, Flydigi Vader 5 Pro 7.2.2.8
CROSS ?= arm-none-eabi-
CC := $(CROSS)gcc
PYTHON ?= python3
OUT ?= out
REFERENCE ?= ../../OTA_F5_MH2113_Refactor_V7228_1130.bin
CPU := -mcpu=cortex-m3 -mthumb
CFLAGS := $(CPU) -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wall -I. --specs=nano.specs
LDFLAGS := $(CPU) -nostdlib -Wl,--gc-sections -T layout.ld
SOURCE := startup/reset.S startup/syscalls.c startup/main.c \
          protocol/init.c protocol/frame.c protocol/dispatch.c
OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o,$(basename $(SOURCE))))
ELF := $(OUT)/main.elf

.PHONY: all compare
all: $(ELF)

compare: $(ELF)
	$(PYTHON) tests/compare.py $< "$(REFERENCE)"

$(ELF): $(OBJECTS) layout.ld imports.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) -o $@ $(OBJECTS) -lgcc -lc_nano

$(OUT)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/%.o: %.S Makefile
	@mkdir -p $(@D)
	$(CC) $(CPU) -c $< -o $@

-include $(OBJECTS:.o=.d)

.PHONY: check
check: compare
	$(PYTHON) -B tests/test_command.py $(ELF)
