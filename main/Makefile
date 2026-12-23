# Main MCU, Flydigi Vader 5 Pro 7.2.2.8
.DELETE_ON_ERROR:

# tools/setup.sh installs the compiler and the libraries here. Copies next to
# the checkout, where older versions of it put them, are found as well.
F5_TOOLS ?= ../work/toolchain
installed = $(firstword $(wildcard $(addsuffix /$(1),$(F5_TOOLS) ../..)) $(F5_TOOLS)/$(1))
GCC12 := $(wildcard $(call installed,gcc12/bin))
CROSS ?= $(if $(GCC12),$(abspath $(GCC12))/)arm-none-eabi-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
PYTHON ?= python3
OUT ?= out
EF_DIR ?= $(call installed,EasyFlash/easyflash)
ST_DIR ?= $(call installed,STM32F10x/Libraries)
CMSIS := $(ST_DIR)/CMSIS/CM3
SPL := $(ST_DIR)/STM32F10x_StdPeriph_Driver
CPU := -mcpu=cortex-m3 -mthumb
OPT := -O2
CFLAGS = $(CPU) -std=gnu11 $(OPT) -ffunction-sections -fdata-sections -Wall -I. --specs=nano.specs
# Frames and records are read through packed structs laid over byte buffers.
CFLAGS += -fno-strict-aliasing
# driver/spl holds nothing but the configuration header that the peripheral
# library looks for. The project's own headers are included with their directory.
CFLAGS += -DSTM32F10X_XL -DUSE_STDPERIPH_DRIVER -Idriver/spl -I$(SPL)/inc \
          -I$(CMSIS)/CoreSupport -I$(CMSIS)/DeviceSupport/ST/STM32F10x
# PASS_TIMING=1 builds an image that times each pass of the main loop for the
# host to read, see system/pass_timing.h. Not for release.
ifeq ($(PASS_TIMING),1)
CFLAGS += -DPASS_TIMING
endif
LDFLAGS := $(CPU) -nostdlib -Wl,--gc-sections -T layout.ld

# Every source under these directories is part of the firmware. The libraries
# contribute only the files named here.
DIRS := base startup driver system control usb storage profile display input haptics lighting mapping protocol
SOURCES := $(sort $(wildcard $(addsuffix /*.c,$(DIRS)) $(addsuffix /*.S,$(DIRS))))
SPL_MODULES := stm32f10x_adc stm32f10x_dma stm32f10x_exti stm32f10x_flash stm32f10x_gpio \
               stm32f10x_iwdg stm32f10x_pwr stm32f10x_spi stm32f10x_tim stm32f10x_usart misc
EF_MODULES := easyflash ef_env ef_utils
MODULES := $(basename $(SOURCES)) $(addprefix spl/,$(SPL_MODULES)) \
           $(addprefix easyflash/,$(EF_MODULES))
OBJECTS := $(addprefix $(OUT)/,$(MODULES:=.o))
# Custom lighting requires an explicit build flag.
DYNAMIC_LIGHTING ?= 0
ifeq ($(filter 1 yes true,$(DYNAMIC_LIGHTING)),)
else
CFLAGS += -DF5_DYNAMIC_LIGHTING=1 -I../prototype/lighting
OBJECTS += $(OUT)/dynamic_lighting/lighting.o
endif
# Rebuild when changing features in the same OUT directory, including
# when returning to the default image after an experimental build.
FEATURES := $(OUT)/features
$(FEATURES): FORCE
	@mkdir -p $(@D)
	@echo "lighting=$(DYNAMIC_LIGHTING) timing=$(PASS_TIMING)" > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi
$(OBJECTS): $(FEATURES)
.DEFAULT_GOAL := all
ELF := $(OUT)/main.elf
BIN := $(OUT)/main.bin

.PHONY: all verify
all: $(BIN)

# The image no longer matches the factory one byte for byte. The tag
# main-reconstruction-v1 does. This checks what the boot code and an update need.
verify: $(BIN)
	@$(PYTHON) -B tests/test_image.py "$(ELF)"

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

FLASH_OBJECTS := $(filter $(OUT)/storage/% $(OUT)/easyflash/%,$(OBJECTS))
$(FLASH_OBJECTS): CFLAGS += -Istorage -I$(EF_DIR)/inc
$(OUT)/easyflash/%.o: $(EF_DIR)/src/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# Warnings are errors in this project's sources. The libraries build with
# their own. Most unused parameters belong to handlers that share a table's
# signature, so that warning stays off.
WARNINGS := -Wextra -Wmissing-prototypes -Wno-unused-parameter -Werror

$(OUT)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(WARNINGS) -MMD -MP -c $< -o $@

$(OUT)/dynamic_lighting/lighting.o: ../prototype/lighting/lighting.c Makefile | $(OUT)/dynamic_lighting
	$(CC) $(CFLAGS) $(WARNINGS) -MMD -MP -c $< -o $@

$(OUT)/dynamic_lighting:
	@mkdir -p $@

$(OUT)/%.o: %.S Makefile
	@mkdir -p $(@D)
	$(CC) $(CPU) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d)

# The tests name struct fields; this lists each field's offset beside the ELF.
LAYOUT := $(OUT)/layout.txt
.PHONY: FORCE
$(LAYOUT): tests/layout.c FORCE
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(WARNINGS) -Istorage -I$(EF_DIR)/inc -S $< -o - | sed -n 's/^@layout //p' > $@

.PHONY: check
check: $(BIN) $(LAYOUT) native
	@set -e; for test in tests/test_*.py; do $(PYTHON) -B "$$test" "$(ELF)"; done

# Runs the same frames, records and profiles through this image and through
# the factory one, built from the tag main-reconstruction-v1, and compares
# what comes out. tests/diff/README.md says how to build REF_ELF.
REF_ELF ?=
DIFF_TESTS := $(wildcard tests/diff/test_*.py)
.PHONY: diff
diff: $(BIN)
	@test -n "$(REF_ELF)" || { echo "diff: set REF_ELF to the factory image's ELF"; exit 1; }
	@set -e; for test in $(DIFF_TESTS); do \
		PYTHONPATH=tests:tests/diff $(PYTHON) -B "$$test" "$(ELF)" "$(REF_ELF)"; done

# Tests of code that touches no hardware, built for the machine that runs
# make and run there with the sanitizers on. Each test names the firmware
# sources it links; whatever those need from other modules the test defines.
# They follow the firmware's aliasing rule, so that the compiler reads the
# overlaid frames the same way.
HOSTCC ?= cc
HOSTFLAGS ?= -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -Werror -fno-strict-aliasing \
             -fsanitize=address,undefined -fno-sanitize-recover=all
NATIVE := $(OUT)/native
NATIVE_TESTS := $(patsubst tests/native/test_%.c,$(NATIVE)/test_%,$(wildcard tests/native/test_*.c))
INPUT_ALONE := $(wildcard input/*.c) tests/native/trace.c tests/native/board.c
$(NATIVE)/test_shortcuts: input/shortcuts.c input/remap.c
$(NATIVE)/test_calibration: $(INPUT_ALONE)
$(NATIVE)/test_scan: input/sample.c input/overrides.c input/debounce.c input/battery.c input/gyro.c \
                     input/activity.c
$(NATIVE)/test_sticks: input/stick.c input/stick_pipeline.c input/rebound.c input/triggers.c \
                       tests/native/trace.c
$(NATIVE)/test_lighting: $(wildcard lighting/*.c) profile/live_lighting.c
$(NATIVE)/test_haptics: $(wildcard haptics/*.c) profile/defaults.c tests/native/trace.c
$(NATIVE)/test_system_policy: control/state_select.c control/sleep_policy.c
$(NATIVE)/test_connection_mode: system/connection_mode.c
$(NATIVE)/test_display: display/icons.c display/policy.c
$(NATIVE)/test_profile_upload: protocol/profile_upload.c
$(NATIVE)/test_haptic_config: system/haptic_config.c haptics/source_policy.c
$(NATIVE)/test_queue: protocol/queue.c
$(NATIVE)/test_reports: protocol/reports.c protocol/companion.c protocol/input_snapshot.c \
                        protocol/keyboard.c
$(NATIVE)/test_rebound: input/rebound.c tests/native/trace.c
$(NATIVE)/test_curve: mapping/curve.c
$(NATIVE)/test_pass_timing: system/pass_timing.c
$(NATIVE)/test_settings_queue: system/change_queue.c
$(NATIVE)/test_radio_commands: protocol/radio_commands.c system/change_queue.c
$(NATIVE)/test_trigger_player: haptics/player.c haptics/waveforms.c
$(NATIVE)/test_injection: protocol/injection.c system/change_queue.c
$(NATIVE)/test_indication: display/indication.c display/policy.c display/dock_state.c
MAPPING_ALONE := $(wildcard mapping/*.c) haptics/source_policy.c profile/defaults.c profile/convert.c profile/cache.c \
                 tests/native/trace.c
$(NATIVE)/test_mapping $(NATIVE)/test_xmul $(NATIVE)/test_convert: $(MAPPING_ALONE)
$(NATIVE)/test_mapping_frame $(NATIVE)/test_mapping_load $(NATIVE)/test_engine_stages: $(MAPPING_ALONE)
$(NATIVE)/test_bindings $(NATIVE)/test_zones $(NATIVE)/test_axis_curves: $(MAPPING_ALONE)
# Four of them answer in place of a neighbour of the module they test, or note
# what it is given.
$(NATIVE)/test_mapping_frame: override HOSTFLAGS += -Wl,--wrap=engine_step,--wrap=engine_load
$(NATIVE)/test_mapping_load: override HOSTFLAGS += \
    -Wl,--wrap=load_curves,--wrap=reset_actions,--wrap=select_layer
$(NATIVE)/test_axis_curves: override HOSTFLAGS += \
    -Wl,--wrap=index_curves,--wrap=transform_axes,--wrap=tilt_configure
$(NATIVE)/test_engine_stages: override HOSTFLAGS += \
    -Wl,--wrap=load_mapping,--wrap=clear_layer,--wrap=curves_init \
    -Wl,--wrap=sample_keys,--wrap=process_curves,--wrap=process_actions \
    -Wl,--wrap=tilt_apply,--wrap=tilt_mapped,--wrap=mask_axes,--wrap=merge_actions \
    -Wl,--wrap=update_buttons,--wrap=update_zones,--wrap=execute_mappings \
    -Wl,--wrap=run_events,--wrap=clear_events,--wrap=clear_layer_events \
    -Wl,--wrap=switch_layer,--wrap=run_macros,--wrap=run_turbo
# usb/ takes register and flash addresses as 32-bit integers, which are
# pointers of another size here, and its headers are the peripheral library's.
$(NATIVE)/test_usb_image $(NATIVE)/test_usb_requests: override HOSTFLAGS += \
    -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast -DSTM32F10X_XL -DUSE_STDPERIPH_DRIVER \
    -Idriver/spl -isystem $(SPL)/inc -isystem $(CMSIS)/CoreSupport \
    -isystem $(CMSIS)/DeviceSupport/ST/STM32F10x
$(NATIVE)/test_usb_image: usb/image.c usb/regions.c tests/native/usb_board.c
# This test answers some requests in place of hid_data_setup().
$(NATIVE)/test_usb_requests: override HOSTFLAGS += -Wl,--wrap=hid_data_setup
$(NATIVE)/test_usb_requests: usb/control.c usb/standard.c usb/io.c usb/hid.c usb/reports.c usb/features.c \
                             usb/descriptors.c usb/image.c usb/regions.c tests/native/usb_board.c
$(NATIVE)/test_dynamic_lighting: system/dynamic_lighting.c ../prototype/lighting/lighting.c
$(NATIVE)/test_dynamic_lighting: override HOSTFLAGS += -DF5_DYNAMIC_LIGHTING=1 -I../prototype/lighting
$(NATIVE)/test_%: tests/native/test_%.c FORCE
	@mkdir -p $(@D)
	@$(HOSTCC) $(HOSTFLAGS) -I. $(filter %.c,$^) -lm -o $@

.PHONY: native
native: $(NATIVE_TESTS)
	@set -e; for test in $(NATIVE_TESTS); do $$test; done

# GCC's static analyzer, then clang-tidy with the project's checks. clang
# reads the same sources as Thumb code and takes the C library headers from
# the Arm toolchain.
CLANG_TIDY ?= clang-tidy
LINTED := $(filter %.c,$(SOURCES))
TIDY_FLAGS = $(filter -DF5_DYNAMIC_LIGHTING=1,$(CFLAGS)) --target=arm-none-eabi $(CPU) -std=gnu11 -fshort-enums -Wall -Wextra \
             -Wno-unused-parameter -I. -Idriver/spl -Istorage -DSTM32F10X_XL -DUSE_STDPERIPH_DRIVER \
             -isystem $(SPL)/inc -isystem $(CMSIS)/CoreSupport \
             -isystem $(CMSIS)/DeviceSupport/ST/STM32F10x -isystem $(EF_DIR)/inc \
             --sysroot=$(shell $(CC) -print-sysroot)
.PHONY: lint
lint:
	$(PYTHON) -B tools/check-layers.py
	$(PYTHON) -B tools/test_check_layers.py
	@set -e; for source in $(LINTED); do \
		$(CC) $(CFLAGS) $(WARNINGS) -Istorage -I$(EF_DIR)/inc -fanalyzer -c $$source -o /dev/null; \
	done
	$(CLANG_TIDY) --quiet --warnings-as-errors='*' $(LINTED) -- $(TIDY_FLAGS)
