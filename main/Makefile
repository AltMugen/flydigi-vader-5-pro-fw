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
OBJDUMP := $(CROSS)objdump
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
# Keep the default object list identical, including linker veneer placement.
DYNAMIC_LIGHTING ?= 0
ifeq ($(filter 1 yes true,$(DYNAMIC_LIGHTING)),)
SOURCES := $(filter-out lighting/dynamic.c system/dynamic_lighting.c display/dynamic_lighting.c,$(SOURCES))
endif
SPL_MODULES := stm32f10x_adc stm32f10x_dma stm32f10x_exti stm32f10x_flash stm32f10x_gpio \
               stm32f10x_iwdg stm32f10x_pwr stm32f10x_spi stm32f10x_tim stm32f10x_usart misc
EF_MODULES := easyflash ef_env ef_utils
MODULES := $(basename $(SOURCES)) $(addprefix spl/,$(SPL_MODULES)) \
           $(addprefix easyflash/,$(EF_MODULES))
OBJECTS := $(addprefix $(OUT)/,$(MODULES:=.o))
# Custom lighting requires an explicit build flag.
ifneq ($(filter 1 yes true,$(DYNAMIC_LIGHTING)),)
CFLAGS += -DF5_DYNAMIC_LIGHTING=1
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
# The tests read the image to test from F5_MAIN_ELF.
PYTEST := F5_MAIN_ELF="$(abspath $(ELF))" $(PYTHON) -B -m pytest
verify: $(BIN)
	@$(PYTEST) tests/test_image.py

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
# T=storage runs tests/test_storage.py alone, and K=cache the tests in what
# runs whose names match.
T ?=
K ?=
check: $(BIN) $(LAYOUT) native
	@$(PYTEST) $(if $(T),tests/test_$(T).py,tests) $(if $(K),-k "$(K)")

# Runs the same frames, records and profiles through this image and through
# the factory one, built from the tag main-reconstruction-v1, and compares
# what comes out. tests/diff/README.md says how to build REF_ELF. Every suite
# runs, whatever the others found, and with -j they run side by side, the
# long ones in DIFF_PARTS parts each. T=pass runs one suite. ACCEPT=DV-<n>
# records what differs under that entry of tests/diff/divergences.toml
# instead of failing.
REF_ELF ?=
ACCEPT ?=
DIFF_SPLIT := commands pass profiles
DIFF_PARTS ?= 4
DIFF_SUITES := $(patsubst tests/diff/test_diff_%.py,%,$(wildcard tests/diff/test_diff_*.py))
DIFF_CHOSEN := $(if $(T),$(filter $(T),$(DIFF_SUITES)),$(DIFF_SUITES))
DIFF_NUMBERS := $(wordlist 1,$(DIFF_PARTS),1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16)
# A job is a suite and the part of it to run: commands.2, or radio.all.
DIFF_JOBS := $(foreach suite,$(DIFF_CHOSEN),$(if $(filter $(suite),$(DIFF_SPLIT)),\
               $(addprefix $(suite).,$(DIFF_NUMBERS)),$(suite).all))
DIFF_TARGETS := $(addprefix diff-,$(DIFF_JOBS))
.PHONY: diff $(DIFF_TARGETS)
diff: $(BIN)
	@test -n "$(REF_ELF)" || { echo "diff: set REF_ELF to the factory image's ELF"; exit 1; }
	@test -n "$(DIFF_JOBS)" || { echo "diff: no suite $(T). The suites are: $(DIFF_SUITES)"; exit 1; }
	+@$(MAKE) --no-print-directory --keep-going --output-sync=target $(DIFF_TARGETS)

# The suites write the recorded answers to one file, so they take turns.
ifneq ($(ACCEPT),)
.NOTPARALLEL:
endif
# The suites import what tests/ and tests/diff hold, beside whatever the
# machine has on PYTHONPATH already. Windows separates the entries otherwise,
# and the shell of Git for Windows rewrites a list that has a relative one.
PATH_SEPARATOR := $(if $(filter Windows_NT,$(OS)),;,:)
DIFF_PATH := $(abspath tests)$(PATH_SEPARATOR)$(abspath tests/diff)$(addprefix $(PATH_SEPARATOR),$(PYTHONPATH))
$(DIFF_TARGETS): diff-%:
	@PYTHONPATH="$(DIFF_PATH)" DIFF_ACCEPT="$(ACCEPT)" \
		DIFF_PART=$(if $(filter .all,$(suffix $*)),1/1,$(patsubst .%,%,$(suffix $*))/$(DIFF_PARTS)) \
		$(PYTHON) -B tests/diff/test_diff_$(basename $*).py "$(ELF)" "$(REF_ELF)"

# Which functions differ from those of OLD_ELF, an image built before a
# change, with addresses left out. A change that only moves or renames code
# lists nothing as changed.
OLD_ELF ?=
.PHONY: functions
functions: $(ELF)
	@test -n "$(OLD_ELF)" || { echo "functions: set OLD_ELF to the ELF built before the change"; exit 1; }
	@$(PYTHON) -B tools/compare-functions.py "$(OBJDUMP)" "$(OLD_ELF)" "$(ELF)"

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
# Six tests run on Linux only. The two of usb/ map memory at the chip's
# addresses and fork to watch a failure, neither of which Windows has. The
# four that put a stand-in in place of a function with --wrap count on a call
# from the function's own file staying with it, where the linker for Windows
# gives that call to the stand-in as well.
ifeq ($(OS),Windows_NT)
NATIVE_SKIPPED := $(addprefix $(NATIVE)/test_,usb_image usb_requests mapping_frame mapping_load \
                    axis_curves engine_stages)
NATIVE_TESTS := $(filter-out $(NATIVE_SKIPPED),$(NATIVE_TESTS))
endif
INPUT_ALONE := $(wildcard input/*.c) tests/native/trace.c tests/native/board.c
$(NATIVE)/test_shortcuts: input/shortcuts.c input/remap.c
$(NATIVE)/test_calibration: $(INPUT_ALONE)
$(NATIVE)/test_scan: input/sample.c input/overrides.c input/debounce.c input/battery.c input/gyro.c \
                     input/activity.c
$(NATIVE)/test_sticks: input/stick.c input/stick_pipeline.c input/rebound.c input/triggers.c \
                       tests/native/trace.c
$(NATIVE)/test_lighting: lighting/decode.c lighting/presets.c profile/live_lighting.c
$(NATIVE)/test_lighting_engine: lighting/dynamic.c
$(NATIVE)/test_lighting_engine: override HOSTFLAGS += -DF5_DYNAMIC_LIGHTING=1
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
$(NATIVE)/test_dynamic_lighting: system/dynamic_lighting.c display/dynamic_lighting.c lighting/dynamic.c
$(NATIVE)/test_dynamic_lighting: override HOSTFLAGS += -DF5_DYNAMIC_LIGHTING=1
$(NATIVE)/test_%: tests/native/test_%.c FORCE
	@mkdir -p $(@D)
	@$(HOSTCC) $(HOSTFLAGS) -I. $(filter %.c,$^) -lm -o $@

.PHONY: native
native: $(NATIVE_TESTS)
	@set -e; for test in $(NATIVE_TESTS); do $$test; done
	@$(if $(NATIVE_SKIPPED),echo "Skipped on Windows: $(notdir $(NATIVE_SKIPPED))")

# GCC's static analyzer, then clang-tidy with the project's checks. clang
# reads the same sources as Thumb code and takes the C library headers from
# the Arm toolchain.
CLANG_TIDY ?= clang-tidy
LINTED := $(filter %.c,$(SOURCES))
TIDY_FLAGS = $(filter -DF5_DYNAMIC_LIGHTING=1,$(CFLAGS)) --target=arm-none-eabi $(CPU) -std=gnu11 -fshort-enums -Wall -Wextra \
             -Wno-unused-parameter -I. -Idriver/spl -Istorage -DSTM32F10X_XL -DUSE_STDPERIPH_DRIVER \
             -isystem $(SPL)/inc -isystem $(CMSIS)/CoreSupport \
             -isystem $(CMSIS)/DeviceSupport/ST/STM32F10x -isystem $(EF_DIR)/inc \
             $(addprefix --sysroot=,$(shell $(CC) -print-sysroot 2>/dev/null))
# The same sources with the same flags in compile_commands.json at the top of
# the repository, for clangd and CLion.
.PHONY: compile-commands
compile-commands:
	@$(PYTHON) -B tools/compile-commands.py $(LINTED) -- $(TIDY_FLAGS)

.PHONY: lint
lint:
	$(PYTHON) -B tools/check-layers.py
	$(PYTHON) -B tools/test_check_layers.py
	$(PYTHON) -B tools/test_compare_functions.py
	$(PYTHON) -B tools/test_dinput_capture.py
	@mkdir -p $(OUT)
	@set -e; for source in $(LINTED); do \
		$(CC) $(CFLAGS) $(WARNINGS) -Istorage -I$(EF_DIR)/inc -fanalyzer -c $$source -o $(OUT)/analyzed.o; \
	done
	$(CLANG_TIDY) --quiet --warnings-as-errors='*' $(LINTED) -- $(TIDY_FLAGS)
