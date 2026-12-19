# Flydigi Vader 5 Pro controller and receiver for the Telink B80.
SHELL := sh
.DELETE_ON_ERROR:
.DEFAULT_GOAL := all

# local.mk is this machine's own settings and is not tracked. It can set any
# variable below, for example F5_TOOLS := ../vader-toolchain.
-include local.mk
include tools/toolchain.env

# tools/setup.sh and tools/setup.ps1 install the SDK and compiler here.
F5_TOOLS ?= work/toolchain
F5_SDK ?= $(F5_TOOLS)/sdk/$(F5_SDK_VERSION)
F5_BIN ?= $(F5_TOOLS)/tc32/bin
# The tests and the doctor read the same paths.
export F5_SDK F5_BIN
CROSS ?= $(abspath $(F5_BIN))/tc32-elf-
# The Windows compiler loads DLLs that sit next to it.
ifeq ($(OS)$(MAKELEVEL),Windows_NT0)
export PATH := $(abspath $(F5_BIN));$(PATH)
endif
HOSTCC ?= cc
ifeq ($(OS),Windows_NT)
PYTHON ?= python
else
PYTHON ?= python3
endif
CLANG_TIDY ?= clang-tidy
CHIP := $(F5_SDK)/chip/B80
DRIVERS := $(CHIP)/drivers
CALIB := $(F5_SDK)/demo/vendor/common/B80/calibration
SDK_LIB := $(DRIVERS)/lib/libdriver_b80.a

TARGET ?= controller
OUT ?= out
override BUILD := $(OUT)/$(TARGET)
ifneq ($(TARGET),controller)
ifneq ($(TARGET),dongle)
$(error Unknown TARGET. Choose controller or dongle)
endif
endif

CFLAGS := -std=gnu99 -O2 -fshort-enums -fshort-wchar -fpack-struct \
          -ffunction-sections -fdata-sections -finline-small-functions -fms-extensions
# SDK headers are system headers, so their warnings stay out of this build.
CPPFLAGS := -I$(TARGET) -Icommon -isystem $(DRIVERS) -isystem $(DRIVERS)/lib/include \
            -isystem $(F5_SDK)/common -isystem $(CALIB)
# The SDK's startup code turns off programming through USB D+ unless told
# not to. Without a debug pin that is the only way to reflash a dead device.
ASFLAGS := -DMCU_STARTUP_FLASH -DMCU_CORE_B80=1 -DDP_THROUGH_SWIRE_DIS=0

CONFIG := Makefile tools/toolchain.env $(wildcard local.mk) $(TARGET)/target.mk
include $(TARGET)/target.mk

# Say what is missing before make reports a rule it cannot find.
NO_TOOLS_GOALS := help doctor clean clean-target
ifneq ($(filter-out $(NO_TOOLS_GOALS),$(or $(MAKECMDGOALS),all)),)
ifeq ($(wildcard $(SDK_LIB)),)
$(error No Telink SDK $(F5_SDK_VERSION) in "$(F5_SDK)". Run tools/setup.sh or tools/setup.ps1, or set F5_SDK; "make doctor" lists what is missing)
endif
ifeq ($(wildcard $(CROSS)gcc $(CROSS)gcc.exe),)
$(error No tc32-elf-gcc in "$(F5_BIN)". Run tools/setup.sh or tools/setup.ps1, or set F5_BIN; "make doctor" lists what is missing)
endif
endif
IMAGE := $(BUILD)/$(NAME)

# flash_common lists every supported flash chip, so their drivers link too.
FLASH_CHIPS := 114485 1160c8 1164c8 13325e 136085 1360c8
SDK := string adc analog bsp clock flash flash_common $(addprefix flash_mid,$(FLASH_CHIPS)) \
       gpio timer $(SDK_EXTRA) usbhw watchdog calibration
SOURCES := $(wildcard common/*.c $(TARGET)/*.c)
MODULES := cstartup_flash div_mod $(SDK) $(basename $(notdir $(SOURCES)))
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(MODULES)))
vpath %.c $(TARGET) common $(DRIVERS) $(DRIVERS)/flash $(F5_SDK)/common $(CALIB)
vpath %.S $(CHIP)/boot $(F5_SDK)/common

.PHONY: all help doctor both controller dongle inspect verify clean clean-target
.PHONY: check check-both check-controller check-dongle compile-commands lint lint-both
all: $(IMAGE).bin

help:
	@echo "make doctor           Check that the SDK, compilers and Python packages are in place"
	@echo "make -j4 both         Build both images"
	@echo "make verify           Check both images, DMA buffers and memory layout"
	@echo "make -j4 check-both   Run the emulator, clean builds and link tests"
	@echo "make inspect          Write disassembly and symbols for TARGET=controller or dongle"
	@echo "make compile-commands Write compile_commands.json for clangd, clang-tidy and CLion"
	@echo "make lint-both        Run clang-tidy on both targets with the checks in .clang-tidy"
	@echo "make clean            Remove build products for both targets"

doctor:
	@CROSS="$(CROSS)" HOSTCC="$(HOSTCC)" PYTHON="$(PYTHON)" CLANG_TIDY="$(CLANG_TIDY)" \
		sh tools/doctor.sh

both: controller dongle
controller dongle:
	$(MAKE) TARGET=$@ all

verify: both
	cmp boot.link "$(F5_SDK)/project/tlsr_tc32/B80/boot.link"
	F5_TARGET=controller OUT="$(OUT)" $(PYTHON) -B tests/test_image.py
	F5_TARGET=dongle OUT="$(OUT)" $(PYTHON) -B tests/test_image.py

check-both: check-controller check-dongle
	F5_TARGET=dongle OUT="$(OUT)" $(PYTHON) -B tests/test_link.py

check-controller check-dongle:
	$(MAKE) TARGET=$(@:check-%=%) check

check: all
	F5_TARGET=$(TARGET) OUT="$(OUT)" $(PYTHON) -B tests/check.py

# TARGET selects which build the shared sources are analyzed as.
compile-commands:
	$(PYTHON) -B tools/compile-commands.py "$(F5_SDK)" "$(F5_BIN)" $(TARGET)

# The shared sources are checked once per target, each time with its defines.
lint: compile-commands
	$(CLANG_TIDY) -p . --quiet $(SOURCES)

lint-both:
	$(MAKE) TARGET=dongle lint
	$(MAKE) TARGET=controller lint

$(BUILD):
	@mkdir -p $@

$(BUILD)/%.o: %.c $(CONFIG) | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -DMCU_CORE_B80=1 $(CFLAGS) -Werror=implicit-function-declaration -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.S $(CONFIG) | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d)

# The SDK sources are built as they are. Only this project is held to warnings.
$(addprefix $(BUILD)/,$(addsuffix .o,$(basename $(notdir $(SOURCES))))): CFLAGS += -Wall -Wextra -Werror

$(IMAGE).elf: $(OBJECTS) $(SDK_LIB) boot.link
	$(CROSS)ld --gc-sections -T boot.link -Map=$(IMAGE).map -o $@ $(OBJECTS) $(SDK_LIB)
	$(CROSS)size $@

$(IMAGE).raw: $(IMAGE).elf
	$(CROSS)objcopy -O binary $< $@

$(BUILD)/image-crc.exe: tools/image-crc.c $(CONFIG) | $(BUILD)
	$(HOSTCC) -O2 -std=c99 -Wall -Wextra $< -o $@

$(IMAGE).bin: $(IMAGE).raw $(BUILD)/image-crc.exe
	$(BUILD)/image-crc.exe $< $@

$(IMAGE).lst: $(IMAGE).elf
	$(CROSS)objdump -d $< > $@

$(BUILD)/symbols.txt: $(IMAGE).elf
	$(CROSS)nm -n -S $< > $@

inspect: $(IMAGE).bin $(IMAGE).lst $(BUILD)/symbols.txt

clean:
	$(MAKE) TARGET=controller clean-target
	$(MAKE) TARGET=dongle clean-target

# Only remove known build products, even with a custom OUT directory.
CLEAN_FILES := $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/image-crc.exe $(BUILD)/symbols.txt \
               $(addprefix $(IMAGE).,elf map raw bin lst)

clean-target:
	@rm -f $(CLEAN_FILES)
