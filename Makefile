# Flydigi Vader 5 Pro controller and receiver for the Telink B80.
SHELL := sh
.DELETE_ON_ERROR:

F5_SDK ?= ../tc_platform_160
F5_BIN ?= ../toolchain/tc32/bin
CROSS ?= $(abspath $(F5_BIN))/tc32-elf-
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
SDK_LIB := $(DRIVERS)/lib/libdriver.a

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
CPPFLAGS := -I$(TARGET) -Icommon -isystem $(DRIVERS) -isystem $(F5_SDK)/common -isystem $(CALIB)
ASFLAGS := -DMCU_STARTUP_FLASH

CONFIG := Makefile $(TARGET)/target.mk
include $(TARGET)/target.mk
IMAGE := $(BUILD)/$(NAME)

SDK := string adc analog bsp clock emi flash gpio timer $(SDK_EXTRA) usbhw watchdog calibration
SOURCES := $(wildcard common/*.c $(TARGET)/*.c)
MODULES := cstartup_flash div_mod $(SDK) $(basename $(notdir $(SOURCES)))
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(MODULES)))
vpath %.c $(TARGET) common driver $(DRIVERS) $(F5_SDK)/common $(CALIB)
vpath %.S $(CHIP)/boot $(F5_SDK)/common

.PHONY: all help both controller dongle inspect verify clean clean-target
.PHONY: check check-both check-controller check-dongle compile-commands lint lint-both
all: $(IMAGE).bin

help:
	@echo "make -j4 both         Build both images"
	@echo "make verify           Check both images, DMA buffers and memory layout"
	@echo "make -j4 check-both   Run the emulator, clean builds and link tests"
	@echo "make inspect          Write disassembly and symbols for TARGET=controller or dongle"
	@echo "make compile-commands Write compile_commands.json for clangd, clang-tidy and CLion"
	@echo "make lint-both        Run clang-tidy on both targets with the checks in .clang-tidy"
	@echo "make clean            Remove build products for both targets"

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

-include $(OBJECTS:.o=.d) $(BUILD)/pm.d

# The SDK sources are built as they are. Only this project is held to warnings.
$(addprefix $(BUILD)/,$(addsuffix .o,$(basename $(notdir $(SOURCES))))) $(BUILD)/pm.o: CFLAGS += -Wall -Wextra -Werror

# Keep clock_time and irq_disable out of line as in the B80 PM driver.
$(BUILD)/pm.o: CFLAGS += -fno-inline

# F5 has a board-specific wakeup routine in the SDK's PM module.
$(BUILD)/libdriver.a: $(SDK_LIB) $(BUILD)/pm.o
	cp "$<" $@.tmp
	$(CROSS)ar rcs $@.tmp $(BUILD)/pm.o
	mv $@.tmp $@

$(IMAGE).elf: $(OBJECTS) $(BUILD)/libdriver.a boot.link
	$(CROSS)ld --gc-sections -T boot.link -Map=$(IMAGE).map -o $@ $(OBJECTS) $(BUILD)/libdriver.a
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
CLEAN_FILES := $(BUILD)/pm.o $(BUILD)/pm.d $(BUILD)/libdriver.a $(BUILD)/libdriver.a.tmp \
               $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/image-crc.exe $(BUILD)/symbols.txt \
               $(addprefix $(IMAGE).,elf map raw bin lst)

clean-target:
	@rm -f $(CLEAN_FILES)
