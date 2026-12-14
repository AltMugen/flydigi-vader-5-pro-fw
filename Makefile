# Standalone development build. Requires GNU make, a POSIX shell, the
# Telink toolchain, SDK 1.5.0 and a host C compiler for the image CRC.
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
BUILD := out/make
IMAGE := $(BUILD)/F5-RF-dev
CFLAGS := -std=gnu99 -O2 -fshort-enums -fshort-wchar -fpack-struct \
          -ffunction-sections -fdata-sections -finline-small-functions -fms-extensions
CPPFLAGS := -DMCU_CORE_B80=1 -DMCU_STARTUP_FLASH -DBLC_PM_DEEP_RETENTION_MODE_EN=1 \
            -I$(CHIP) -I$(DRIVERS) -I$(F5_SDK)/common

APP := cache calibration checksum control cycle data descriptors desktop entry \
       hid_timer host input input_path link metadata more queue radio receive \
       routes service stock storage tx update usb wakeup
SDK := adc analog bsp clock emi flash gpio timer uart usbhw watchdog string
LIBOBJS := otp otp_base otp_read pm pm_32k_rc random rf_drv
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,boot div_mod $(APP) $(SDK) $(LIBOBJS)))
vpath %.c $(DRIVERS) $(F5_SDK)/common

.PHONY: all clean exact check
all: $(IMAGE).bin

$(BUILD):
	@mkdir -p $@

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/div_mod.o: $(F5_SDK)/common/div_mod.S Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -c $< -o $@

# Fill the two reserved bytes in a private copy of the SDK vectors.
$(BUILD)/boot.S: $(CHIP)/boot/cstartup_flash.S Makefile | $(BUILD)
	sed '/^[[:space:]]*\.org[[:space:]]*0x8[[:space:]]*$$/i\ .org 6; .short 0x025d' $< > $@
	@grep -q '0x025d' $@

$(BUILD)/boot.o: $(BUILD)/boot.S Makefile
	$(CROSS)gcc $(CPPFLAGS) -I$(CHIP)/boot -MMD -MP -c $< -o $@

$(addprefix $(BUILD)/,$(addsuffix .o,$(filter-out pm,$(LIBOBJS)))): $(LIB) Makefile | $(BUILD)
	cd $(BUILD) && "$(abspath $(CROSS)ar)" x "$(abspath $<)" $(@F)
# Keep the SDK RAM section intact. Link the application wakeup routine as
# the strong definition, and expose the SDK helper it calls.
$(BUILD)/pm.o: $(LIB) Makefile | $(BUILD)
	cd $(BUILD) && "$(abspath $(CROSS)ar)" x "$(abspath $<)" pm.o && mv pm.o pm-sdk.o
	$(CROSS)objcopy --weaken-symbol=cpu_wakeup_init --globalize-symbol=cpu_wakeup_no_deepretn_back_init $(BUILD)/pm-sdk.o $@

ifeq ($(filter clean,$(MAKECMDGOALS)),)
-include $(OBJECTS:.o=.d)
endif

$(IMAGE).elf: $(OBJECTS) firmware.ld symbols.ld
	$(CROSS)ld -T firmware.ld -Map=$(IMAGE).map -o $@ $(OBJECTS)
	$(CROSS)size $@

$(IMAGE).raw: $(IMAGE).elf
	$(CROSS)objcopy -O binary $< $@

$(BUILD)/image-crc.exe: tools/image-crc.c Makefile | $(BUILD)
	$(HOSTCC) -O2 -std=c99 -Wall -Wextra $< -o $@

$(IMAGE).bin: $(IMAGE).raw $(BUILD)/image-crc.exe
	$(BUILD)/image-crc.exe $< $@

# Independent research and verification targets. Only these use Python.
exact:
	$(PYTHON) -B build.py --exact
	$(PYTHON) -B verify.py --exact --strict

check:
	$(PYTHON) -B check.py

clean:
	@rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/boot.S $(BUILD)/pm-sdk.o $(BUILD)/image-crc.exe \
	       $(IMAGE).elf $(IMAGE).map $(IMAGE).raw $(IMAGE).bin
