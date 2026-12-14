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
# "exact" uses the same linker and CRC tool, with reconstructed branch weights
# and just the required prefix of the SDK's monolithic power-management code.
EXACT := $(filter exact check,$(MAKECMDGOALS))
ifneq ($(EXACT),)
BUILD := out/make-exact
IMAGE := $(BUILD)/F5-RF-1048
PROFILE_FLAGS := $(shell $(PYTHON) -B branch_weights.py --flags)
ifeq ($(strip $(PROFILE_FLAGS)),)
$(error Could not load TC32 profile flags)
endif
else
BUILD := out/make
IMAGE := $(BUILD)/F5-RF-dev
endif
CFLAGS := -std=gnu99 -O2 -fshort-enums -fshort-wchar -fpack-struct \
          -ffunction-sections -fdata-sections -finline-small-functions -fms-extensions
CPPFLAGS := -DMCU_CORE_B80=1 -DMCU_STARTUP_FLASH -DBLC_PM_DEEP_RETENTION_MODE_EN=1 \
            -I$(CHIP) -I$(DRIVERS) -I$(F5_SDK)/common

APP := cache calibration checksum control cycle data descriptors desktop entry \
       hid_timer host input input_path link metadata more queue radio receive \
       routes service stock storage tx update usb wakeup
SDK := adc analog bsp clock emi flash gpio timer uart usbhw watchdog string
PROFILE_UNITS := update
LIBOBJS := otp otp_base otp_read pm pm_32k_rc random rf_drv
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,boot div_mod $(APP) $(SDK) $(LIBOBJS)))
vpath %.c $(DRIVERS) $(F5_SDK)/common

.PHONY: all clean exact check
all: $(IMAGE).bin

$(BUILD):
	@mkdir -p $@

$(BUILD)/routes.o: CFLAGS += -fno-tree-forwprop
$(BUILD)/input.o: CFLAGS += -fno-tree-vrp
# Keep the GCC estimate of loop iterations separate from the actual page size.
$(BUILD)/checksum.o: CFLAGS += -fno-tree-ccp --param max-predicted-iterations=64
$(BUILD)/storage.o: CFLAGS += -fno-tree-sink

ifneq ($(EXACT),)
$(addprefix $(BUILD)/,$(addsuffix .o,$(PROFILE_UNITS))): $(BUILD)/%.o: %.c branch_weights.py Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(CFLAGS) -ftest-coverage -c $< -o $@
	$(PYTHON) -B branch_weights.py $(@:.o=.gcno)
	$(CROSS)gcc $(CPPFLAGS) $(CFLAGS) $(PROFILE_FLAGS) -MMD -MP -c $< -o $@
endif

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/div_mod.o: $(F5_SDK)/common/div_mod.S Makefile | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) -c $< -o $@

# Fill the two reserved bytes in a private copy of the SDK vectors.
$(BUILD)/boot.S: $(CHIP)/boot/cstartup_flash.S Makefile | $(BUILD)
	sed '/^[[:space:]]*\.org[[:space:]]*0x8[[:space:]]*$$/i\ .org 6; .short 0x025d' "$(abspath $<)" > $@
	@grep -q '0x025d' $@

$(BUILD)/boot.o: $(BUILD)/boot.S Makefile
	$(CROSS)gcc $(CPPFLAGS) -I$(CHIP)/boot -MMD -MP -c $< -o $@

$(addprefix $(BUILD)/,$(addsuffix .o,$(filter-out pm,$(LIBOBJS)))): $(LIB) Makefile | $(BUILD)
	cd $(BUILD) && "$(abspath $(CROSS)ar)" x "$(abspath $<)" $(@F)

ifneq ($(EXACT),)
$(BUILD)/pm.o: $(LIB) pm_prefix.py match.py Makefile | $(BUILD)
	$(PYTHON) -B pm_prefix.py $< $(BUILD)/pm-sdk.o
	$(CROSS)objcopy --globalize-symbol=cpu_wakeup_no_deepretn_back_init $(BUILD)/pm-sdk.o $@
else
# Keep the SDK RAM section intact. Link the application wakeup routine as
# the strong definition, and expose the SDK helper it calls.
$(BUILD)/pm.o: $(LIB) Makefile | $(BUILD)
	@mkdir -p $(BUILD)/sdk
	cd $(BUILD)/sdk && "$(abspath $(CROSS)ar)" x "$(abspath $<)" pm.o
	$(CROSS)objcopy --weaken-symbol=cpu_wakeup_init --globalize-symbol=cpu_wakeup_no_deepretn_back_init $(BUILD)/sdk/pm.o $@
endif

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

exact: $(IMAGE).bin
	@echo "b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec  $<" | sha256sum -c -

check: exact
	$(MAKE) all
	$(PYTHON) -B check.py --make

clean:
	@rm -f $(foreach dir,out/make out/make-exact,\
	    $(addprefix $(dir)/,$(notdir $(OBJECTS) $(OBJECTS:.o=.d)) boot.S pm-sdk.o sdk/pm.o image-crc.exe \
	    $(addsuffix .gcno,$(PROFILE_UNITS)) $(addsuffix .gcda,$(PROFILE_UNITS)))) \
	    $(foreach ext,elf map raw bin,out/make/F5-RF-dev.$(ext) out/make-exact/F5-RF-1048.$(ext))
