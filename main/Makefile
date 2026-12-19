# Main MCU, Flydigi Vader 5 Pro 7.2.2.8
CROSS ?= arm-none-eabi-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
MH_CC ?= ../../gcc10/bin/arm-none-eabi-gcc
PYTHON ?= python3
OUT ?= out
REFERENCE ?= ../../OTA_F5_MH2113_Refactor_V7228_1130.bin
EF_DIR ?= ../../EasyFlash/easyflash
ST_DIR ?= ../../STM32F10x/Libraries
CMSIS := $(ST_DIR)/CMSIS/CM3
SPL := $(ST_DIR)/STM32F10x_StdPeriph_Driver
CPU := -mcpu=cortex-m3 -mthumb
OPT := -O2
CFLAGS = $(CPU) -std=gnu11 $(OPT) -ffunction-sections -fdata-sections -Wall -I. --specs=nano.specs
CFLAGS += -DSTM32F10X_XL -DUSE_STDPERIPH_DRIVER -Idriver -I$(SPL)/inc \
          -I$(CMSIS)/CoreSupport -I$(CMSIS)/DeviceSupport/ST/STM32F10x
LDFLAGS := $(CPU) -nostdlib -Wl,--gc-sections -T layout.ld
SOURCE := $(wildcard startup/*.S startup/*.c driver/*.c system/*.c storage/*.c \
                    usb/*.c input/*.c haptics/*.c lighting/*.c protocol/*.c mapping/*.c)
# SRAM routines share one output section in this order.
RAM := driver/clock_init input/filter input/calibration_update input/gyro_filter \
       input/stick_filter input/radius input/rebound_filter input/compensation \
       protocol/queue mapping/merge mapping/transform mapping/interpolate
SOURCE := $(addsuffix .c,$(RAM)) $(filter-out $(addsuffix .c,$(RAM)),$(SOURCE))
OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o,$(basename $(SOURCE))))
EF_OBJECTS := $(addprefix $(OUT)/easyflash/,easyflash.o ef_env.o ef_utils.o)
PERIPHERALS := adc dma exti flash gpio iwdg pwr rcc spi tim usart
SPL_OBJECTS := $(addprefix $(OUT)/spl/stm32f10x_,$(addsuffix .o,$(PERIPHERALS))) $(OUT)/spl/misc.o
OBJECTS += $(EF_OBJECTS) $(SPL_OBJECTS)
ELF := $(OUT)/main.elf
BIN := $(OUT)/main.bin
SHA256 := 16f5c6e953fa14758bc337e9f61c5ecad75dd7a01918b7a72a66763d82a542db

.PHONY: all verify compare
all: $(BIN)

verify: $(BIN)
	@printf '%s  %s\n' "$(SHA256)" "$<" | sha256sum --check -

compare: verify
	cmp "$(BIN)" "$(REFERENCE)"

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@

$(ELF): $(OBJECTS) layout.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) -o $@ $(OBJECTS) -lgcc -lc_nano

$(OUT)/spl/%.o: $(SPL)/src/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# MH2113 uses the same timeout for both flash operations.
$(OUT)/spl/stm32f10x_flash.o: $(SPL)/src/stm32f10x_flash.c Makefile
	@mkdir -p $(@D)
	sed -E '/^#define (Erase|Program)Timeout/s/0x[0-9A-Fa-f]+/0x70000000/' $< > $(@:.o=.c)
	$(CC) $(CFLAGS) -MMD -MP -c $(@:.o=.c) -o $@

# The diagnostic messages include the original __FILE__ value.
EF_SRC := D:/work/MH2103/F5_MH2113_actor_rewrite/Firmware/Driver/easyflash/src
$(EF_OBJECTS) $(OUT)/system/board.o $(filter $(OUT)/storage/%,$(OBJECTS)): CFLAGS += -Istorage -I$(EF_DIR)/inc
$(OUT)/easyflash/%.o: $(EF_DIR)/src/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fmacro-prefix-map=$(EF_DIR)/src=$(EF_SRC) -MMD -MP -c $< -o $@

# This release omits one debug message but keeps the original assertion line numbers.
$(OUT)/easyflash/ef_env.o: $(EF_DIR)/src/ef_env.c Makefile
	@mkdir -p $(@D)
	sed '/EF_DEBUG("ENV start address/s/.*//' $< > $(@D)/ef_env.c
	$(CC) $(CFLAGS) -fmacro-prefix-map=$(@D)=$(EF_SRC) -MMD -MP -c $(@D)/ef_env.c -o $@

# The PLL helper in libmh2103_gnu10.a was built separately from the application.
$(OUT)/driver/pll.o: CC := $(MH_CC)
$(OUT)/driver/pll.o: OPT := -O1

$(OUT)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/%.o: %.S Makefile
	@mkdir -p $(@D)
	$(CC) $(CPU) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d)

.PHONY: check
check: verify
	$(PYTHON) -B tests/test_command.py $(ELF)
	$(PYTHON) -B tests/test_factory.py $(ELF)
	$(PYTHON) -B tests/test_injection.py $(ELF)
	$(PYTHON) -B tests/test_driver.py $(ELF)
	$(PYTHON) -B tests/test_system.py $(ELF)
	$(PYTHON) -B tests/test_scheduler.py $(ELF)
	$(PYTHON) -B tests/test_power.py $(ELF)
	$(PYTHON) -B tests/test_transport.py $(ELF)
	$(PYTHON) -B tests/test_dock.py $(ELF)
	$(PYTHON) -B tests/test_reports.py $(ELF)
	$(PYTHON) -B tests/test_storage.py $(ELF)
	$(PYTHON) -B tests/test_profiles.py $(ELF)
	$(PYTHON) -B tests/test_lighting.py $(ELF)
	$(PYTHON) -B tests/test_settings.py $(ELF)
	$(PYTHON) -B tests/test_usb.py $(ELF)
	$(PYTHON) -B tests/test_input.py $(ELF)
	$(PYTHON) -B tests/test_mapping.py $(ELF)
	$(PYTHON) -B tests/test_curves.py $(ELF)
	$(PYTHON) -B tests/test_shortcuts.py $(ELF)
	$(PYTHON) -B tests/test_haptics.py $(ELF)
	$(PYTHON) -B tests/test_board.py $(ELF)
