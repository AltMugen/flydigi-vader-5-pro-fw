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
SDK_LIB := $(DRIVERS)/lib/libdriver.a
# Developer builds also work without the optional Telink packaging tool.
ifeq ($(MAKECMDGOALS),dev)
BUILD := out/make
IMAGE := $(BUILD)/F5-RF-dev
FW_CHECK :=
else
BUILD := out/make-exact
IMAGE := $(BUILD)/F5-RF-1048
ifeq ($(OS),Windows_NT)
FW_CHECK ?= $(wildcard ../tc_ble_simple_sdk/b80_ble_sdk/script/tl_check_fw/tl_check_fw2.exe)
endif
endif

CFLAGS := -std=gnu99 -O2 -fshort-enums -fshort-wchar -fpack-struct \
          -ffunction-sections -fdata-sections -finline-small-functions -fms-extensions
CPPFLAGS := -DMCU_CORE_B80=1 -DMCU_STARTUP_FLASH -DBLC_PM_DEEP_RETENTION_MODE_EN=1 \
            -I$(CHIP) -I$(DRIVERS) -I$(F5_SDK)/common

# The order of the objects determines the order of flash and RAM code.
APP := irq control queue reports settings entry update state radio link cycle storage \
       host desktop usb endpoints input cache calibration checksum metadata
# tone.c implements the F5 test mode next to the B80 drivers.
SDK := string adc analog tone bsp clock emi flash gpio timer uart usbhw watchdog
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,boot div_mod $(SDK) $(APP)))
DRIVER_DIR ?= $(BUILD)
LIB := $(DRIVER_DIR)/libdriver.a
vpath %.c driver $(DRIVERS) $(F5_SDK)/common

.PHONY: all clean dev exact check driver
all dev: $(IMAGE).bin

$(BUILD):
	@mkdir -p $@

# Rebuild the driver archive from one object per source, in filename order.
# The B80 1.5.0 archive contains two identical copies of random.o.
DRIVER_OBJS = $(sort $(shell $(CROSS)ar t "$(SDK_LIB)"))
driver: $(BUILD)/libdriver.a
$(BUILD)/libdriver.a: $(SDK_LIB) $(BUILD)/pm.o
	@mkdir -p $(BUILD)/driver
	cd $(BUILD)/driver && $(CROSS)ar x "$(abspath $<)"
	cp $(BUILD)/pm.o $(BUILD)/driver/
	$(CROSS)ar rcs $@.tmp $(addprefix $(BUILD)/driver/,$(DRIVER_OBJS))
	mv $@.tmp $@

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/div_mod.o: $(F5_SDK)/common/div_mod.S Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -c $< -o $@

$(BUILD)/boot.o: $(CHIP)/boot/cstartup_flash.S Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -MMD -MP -c $< -o $@

ifeq ($(filter clean,$(MAKECMDGOALS)),)
-include $(OBJECTS:.o=.d) $(BUILD)/pm.d
endif

$(IMAGE).elf: $(OBJECTS) $(LIB) boot.link
	$(CROSS)gcc -nostdlib -T boot.link -Wl,--gc-sections,-Map=$(IMAGE).map -o $@ $(OBJECTS) -L$(DRIVER_DIR) -ldriver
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

exact: $(IMAGE).bin
	@echo "b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec  $<" | sha256sum -c -

check: exact
	$(MAKE) dev FW_CHECK=
	$(PYTHON) -B check.py --make

clean:
	@rm -f $(foreach dir,out/make out/make-exact,\
	    $(addprefix $(dir)/,$(notdir $(OBJECTS) $(OBJECTS:.o=.d)) pm.o pm.d libdriver.a libdriver.a.tmp image-crc.exe) $(wildcard $(dir)/driver/*.o)) \
	    $(foreach ext,elf map raw bin,out/make/F5-RF-dev.$(ext) out/make-exact/F5-RF-1048.$(ext))
