# Flydigi Vader 5 Pro controller and receiver for the Telink B80.
SHELL := sh
.DELETE_ON_ERROR:

F5_SDK ?= ../tc_platform_150
F5_BIN ?= ../toolchain/tc32/bin
CROSS ?= $(abspath $(F5_BIN))/tc32-elf-
HOSTCC ?= cc
PYTHON ?= python
CHIP := $(F5_SDK)/chip/B80
DRIVERS := $(CHIP)/drivers
CALIB := $(F5_SDK)/demo/vendor/common/B80/calibration
SDK_LIB := $(DRIVERS)/lib/libdriver.a

TARGET ?= controller
OUT ?= out
override BUILD := $(OUT)/$(TARGET)$(SUFFIX)
ifneq ($(TARGET),controller)
ifneq ($(TARGET),dongle)
$(error Unknown TARGET. Choose controller or dongle)
endif
endif

ifeq ($(OS),Windows_NT)
FW_CHECK ?= $(wildcard ../tc_ble_simple_sdk/b80_ble_sdk/script/tl_check_fw/tl_check_fw2.exe)
endif

CFLAGS := -std=gnu99 -O2 -fshort-enums -fshort-wchar -fpack-struct \
          -ffunction-sections -fdata-sections -finline-small-functions -fms-extensions
CPPFLAGS := -I$(TARGET) -Icommon -I$(DRIVERS) -I$(F5_SDK)/common -I$(CALIB)
ASFLAGS := -DMCU_STARTUP_FLASH

CONFIG := Makefile $(TARGET)/target.mk
include $(TARGET)/target.mk
IMAGE := $(BUILD)/$(NAME)

# tone.c implements the F5 test mode next to the B80 drivers.
SDK := string adc analog tone bsp clock emi flash gpio timer $(SDK_EXTRA) usbhw watchdog
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,cstartup_flash div_mod $(SDK) $(APP)))
LOCAL_DRIVERS := $(patsubst driver/%.c,$(BUILD)/%.o,$(wildcard driver/*.c))
COMPILED := $(OBJECTS) $(LOCAL_DRIVERS)
DRIVER_DIR ?= $(BUILD)
LIB := $(DRIVER_DIR)/libdriver.a
vpath %.c $(TARGET) common driver $(DRIVERS) $(F5_SDK)/common $(CALIB)
vpath %.S $(CHIP)/boot $(F5_SDK)/common

.PHONY: all help controller dongle both verify check-linker
.PHONY: driver dev exact compare progress check check-both check-controller check-dongle
.PHONY: clean clean-target
all: $(IMAGE).bin

help:
	@echo "make -j4 both          Build both images and verify SHA-256"
	@echo "make controller        Build and verify the controller radio"
	@echo "make dongle            Build and verify the USB receiver"
	@echo "make verify            Compare both images and the SDK linker script"
	@echo "make -j4 check-both    Run both regression suites and the link tests"
	@echo "make clean             Remove build products for both targets"
	@echo "Use TARGET=controller (default) or TARGET=dongle with all, exact, check, compare or progress."

# Each target has its own include paths, objects and driver archive.
both: controller dongle
controller dongle:
	$(MAKE) TARGET=$@ exact

verify: both check-linker
	$(MAKE) TARGET=controller compare
	$(MAKE) TARGET=dongle compare

check-linker:
	cmp boot.link "$(F5_SDK)/project/tlsr_tc32/B80/boot.link"

check-both: check-controller check-dongle
	F5_TARGET=dongle OUT="$(OUT)" $(PYTHON) -B tests/test_link.py

check-controller check-dongle:
	$(MAKE) TARGET=$(@:check-%=%) check

check: exact compare dev check-linker
	F5_TARGET=$(TARGET) REFERENCE="$(REFERENCE)" OUT="$(OUT)" $(PYTHON) -B tests/check.py

# Exercise the portable C packer in a separate output directory.
dev:
	$(MAKE) SUFFIX=-dev FW_CHECK= all

$(BUILD):
	@mkdir -p $@

# Preserve the factory RAM order in files containing only data definitions.
$(addprefix $(BUILD)/,$(addsuffix .o,$(ORDERED_DATA))): CFLAGS += -fno-toplevel-reorder

# The SDK's pm.o calls clock_time and irq_disable as local functions.
$(BUILD)/pm.o: CFLAGS += -fno-inline

# Rebuild the driver archive from one object per source, in filename order.
# The B80 1.5.0 archive contains two identical copies of random.o.
DRIVER_MEMBERS = $(sort $(shell $(CROSS)ar t "$(SDK_LIB)"))
driver: $(BUILD)/libdriver.a
$(BUILD)/libdriver.a: $(SDK_LIB) $(LOCAL_DRIVERS)
	@mkdir -p $(BUILD)/driver
	cd $(BUILD)/driver && $(CROSS)ar x "$(abspath $<)"
	cp $(LOCAL_DRIVERS) $(BUILD)/driver/
	$(CROSS)ar rcs $@.tmp $(addprefix $(BUILD)/driver/,$(DRIVER_MEMBERS))
	mv $@.tmp $@

$(BUILD)/%.o: %.c $(CONFIG) | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -DMCU_CORE_B80=1 $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.S $(CONFIG) | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c $< -o $@

-include $(COMPILED:.o=.d)

$(IMAGE).elf: $(OBJECTS) $(LIB) boot.link
	$(CROSS)ld --gc-sections -T boot.link -Map=$(IMAGE).map -o $@ $(OBJECTS) -L$(DRIVER_DIR) -ldriver
	$(CROSS)size $@

$(IMAGE).raw: $(IMAGE).elf
	$(CROSS)objcopy -O binary $< $@

# tl_check_fw2 pads to 16 bytes, sets the check type and length, and appends the CRC.
# Keep the unmodified objcopy output for comparison with the portable packer.
ifneq ($(strip $(FW_CHECK)),)
$(IMAGE).bin: $(IMAGE).raw $(FW_CHECK)
	cp $< $@
	cd $(BUILD) && "$(abspath $(FW_CHECK))" $(@F)
else
$(BUILD)/image-crc.exe: tools/image-crc.c $(CONFIG) | $(BUILD)
	$(HOSTCC) -O2 -std=c99 -Wall -Wextra $< -o $@

$(IMAGE).bin: $(IMAGE).raw $(BUILD)/image-crc.exe
	$(BUILD)/image-crc.exe $< $@
endif

$(IMAGE).lst: $(IMAGE).elf
	$(CROSS)objdump -d $< > $@

$(BUILD)/symbols.txt: $(IMAGE).elf
	$(CROSS)nm -n -S $< > $@

exact: $(IMAGE).bin $(IMAGE).lst $(BUILD)/symbols.txt
	@echo "$(SHA256)  $<" | sha256sum -c -

compare: $(IMAGE).bin
	cmp "$<" "$(REFERENCE)"

progress: $(IMAGE).bin
	@echo "$(SHA256)  $(REFERENCE)" | sha256sum -c -
	@$(PYTHON) tools/progress.py "$<" "$(REFERENCE)"

clean:
	$(MAKE) TARGET=controller clean-target
	$(MAKE) TARGET=dongle clean-target

# Only remove known build products, even with a custom OUT directory.
CLEAN_FILES := $(notdir $(COMPILED) $(COMPILED:.o=.d)) driver/*.o libdriver.a libdriver.a.tmp \
               image-crc.exe symbols.txt ranges.tsv progress.txt \
               $(addprefix $(NAME).,elf map raw bin lst)

clean-target:
	@rm -f $(addprefix $(BUILD)/,$(CLEAN_FILES)) $(addprefix $(BUILD)-dev/,$(CLEAN_FILES))
