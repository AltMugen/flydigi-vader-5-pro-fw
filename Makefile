# F5 RF firmware for the Telink B80.
SHELL := sh
.DELETE_ON_ERROR:
.DEFAULT_GOAL := all

F5_SDK ?= ../tc_platform_150
F5_BIN ?= ../toolchain/tc32/bin
CROSS ?= $(abspath $(F5_BIN))/tc32-elf-
HOSTCC ?= cc
PYTHON ?= python
CHIP := $(F5_SDK)/chip/B80
DRIVERS := $(CHIP)/drivers
CALIB := $(F5_SDK)/demo/vendor/common/B80/calibration
SDK_LIB := $(DRIVERS)/lib/libdriver.a

BUILD := out/make-exact
IMAGE := $(BUILD)/F5-RF-1048
ifeq ($(OS),Windows_NT)
FW_CHECK ?= $(wildcard ../tc_ble_simple_sdk/b80_ble_sdk/script/tl_check_fw/tl_check_fw2.exe)
endif

CFLAGS := -std=gnu99 -O2 -fshort-enums -fshort-wchar -fpack-struct \
          -ffunction-sections -fdata-sections -finline-small-functions -fms-extensions
CPPFLAGS := -I$(DRIVERS) -I$(F5_SDK)/common -I$(CALIB)
ASFLAGS := -DMCU_STARTUP_FLASH

# The order of the objects determines the order of flash and RAM code.
APP := irq control queue reports settings entry update state radio link cycle storage \
       host desktop usb endpoints input cache calibration crc32 checksum
# tone.c implements the F5 test mode next to the B80 drivers.
SDK := string adc analog tone bsp clock emi flash gpio timer uart usbhw watchdog
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,cstartup_flash div_mod $(SDK) $(APP)))
LOCAL_DRIVERS := $(patsubst driver/%.c,$(BUILD)/%.o,$(wildcard driver/*.c))
DRIVER_DIR ?= $(BUILD)
LIB := $(DRIVER_DIR)/libdriver.a
vpath %.c driver $(DRIVERS) $(F5_SDK)/common $(CALIB)
vpath %.S $(CHIP)/boot $(F5_SDK)/common

.PHONY: all clean dev exact check driver
all: $(IMAGE).bin

# Exercise the portable C packer in a separate output directory.
dev:
	$(MAKE) BUILD=out/make IMAGE=out/make/F5-RF-dev FW_CHECK= all

$(BUILD):
	@mkdir -p $@

# The SDK archive keeps clock_time and irq_disable as local functions in pm.o.
# Disable inlining only for sources built into the library.
$(LOCAL_DRIVERS): CFLAGS += -fno-inline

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

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -DMCU_CORE_B80=1 $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.S Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c $< -o $@

COMPILED := $(OBJECTS) $(LOCAL_DRIVERS)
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
$(BUILD)/image-crc.exe: tools/image-crc.c Makefile | $(BUILD)
	$(HOSTCC) -O2 -std=c99 -Wall -Wextra $< -o $@

$(IMAGE).bin: $(IMAGE).raw $(BUILD)/image-crc.exe
	$(BUILD)/image-crc.exe $< $@
endif

$(IMAGE).lst: $(IMAGE).elf
	$(CROSS)objdump -d $< > $@

$(BUILD)/symbols.txt: $(IMAGE).elf
	$(CROSS)nm -n -S $< > $@

exact: $(IMAGE).bin $(IMAGE).lst $(BUILD)/symbols.txt
	@echo "b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec  $<" | sha256sum -c -

check: exact dev
	$(PYTHON) -B tests/check.py

clean:
	@rm -f $(foreach dir,out/make out/make-exact,\
	    $(addprefix $(dir)/,$(notdir $(COMPILED) $(COMPILED:.o=.d)) libdriver.a libdriver.a.tmp \
	    image-crc.exe symbols.txt ranges.tsv progress.txt) $(wildcard $(dir)/driver/*.o)) \
	    $(foreach ext,elf map raw bin lst,out/make/F5-RF-dev.$(ext) out/make-exact/F5-RF-1048.$(ext))
