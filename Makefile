# B80 RF firmware. Plain GCC and the original Telink startup and library.
SHELL := sh
.DELETE_ON_ERROR:
.DEFAULT_GOAL := all

F5_SDK ?= ../tc_platform_150
F5_BIN ?= ../toolchain/tc32/bin
CROSS ?= $(F5_BIN)/tc32-elf-
HOSTCC ?= cc
PYTHON ?= python
CHIP := $(F5_SDK)/chip/B80
DRIVERS := $(CHIP)/drivers
LIB := $(DRIVERS)/lib/libdriver.a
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

APP := cache calibration checksum control cycle data descriptors desktop entry \
       hid_timer host input input_path link metadata more pm queue radio receive \
       routes service stock storage tx update usb wakeup
SDK := adc analog bsp clock emi flash gpio timer uart usbhw watchdog string
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,boot div_mod $(APP) $(SDK)))
vpath %.c $(DRIVERS) $(F5_SDK)/common

.PHONY: all clean dev exact check
all dev: $(IMAGE).bin

$(BUILD):
	@mkdir -p $@

# The B80 library calls even the small clock and IRQ helpers out of line.
$(BUILD)/pm.o: CFLAGS += -fno-inline
$(BUILD)/routes.o: CFLAGS += -fno-tree-forwprop
$(BUILD)/input.o: CFLAGS += -fno-tree-vrp -fno-gcse
# Keep the GCC estimate of loop iterations separate from the actual page size.
$(BUILD)/checksum.o: CFLAGS += --param max-predicted-iterations=64

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/div_mod.o: $(F5_SDK)/common/div_mod.S Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -c $< -o $@

$(BUILD)/boot.o: $(CHIP)/boot/cstartup_flash.S Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -MMD -MP -c $< -o $@

ifeq ($(filter clean,$(MAKECMDGOALS)),)
-include $(OBJECTS:.o=.d)
endif

$(IMAGE).elf: $(OBJECTS) $(LIB) firmware.ld symbols.ld
	$(CROSS)gcc -nostdlib -T firmware.ld -Wl,-Map=$(IMAGE).map -o $@ $(OBJECTS) -L$(DRIVERS)/lib -ldriver
	$(CROSS)size $@

$(IMAGE).raw: $(IMAGE).elf
	$(CROSS)objcopy -O binary $< $@

# tl_check_fw2 stamps the check type at offsets 6..7 and appends the CRC.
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
	    $(addprefix $(dir)/,$(notdir $(OBJECTS) $(OBJECTS:.o=.d)) image-crc.exe)) \
	    $(foreach ext,elf map raw bin,out/make/F5-RF-dev.$(ext) out/make-exact/F5-RF-1048.$(ext))
