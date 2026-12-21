# Flydigi Vader 5 Pro controller radio and USB receiver for the Telink B80.
# The main MCU's firmware has its own Makefile in main/. The targets with main
# in their name run that one.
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
# "make venv" installs the test packages and clang-format into work/venv, and
# the tests and "make format" then use it.
ifeq ($(OS),Windows_NT)
SYSTEM_PYTHON ?= python
VENV_PYTHON := work/venv/Scripts/python.exe
VENV_CLANG_FORMAT := work/venv/Scripts/clang-format.exe
else
SYSTEM_PYTHON ?= python3
VENV_PYTHON := work/venv/bin/python
VENV_CLANG_FORMAT := work/venv/bin/clang-format
endif
PYTHON ?= $(or $(wildcard $(VENV_PYTHON)),$(SYSTEM_PYTHON))
CLANG_TIDY ?= clang-tidy
CLANG_FORMAT ?= $(VENV_CLANG_FORMAT)
CHIP := $(F5_SDK)/chip/B80
DRIVERS := $(CHIP)/drivers
CALIB := $(F5_SDK)/demo/vendor/common/B80/calibration
SDK_LIB := $(DRIVERS)/lib/libdriver_b80.a
LINK_SCRIPT := $(F5_SDK)/project/tlsr_tc32/B80/boot.link

TARGET ?= controller
OUT ?= out
ifeq ($(strip $(OUT)),)
$(error OUT is empty)
endif
override BUILD := $(OUT)/$(TARGET)
ifneq ($(TARGET),controller)
ifneq ($(TARGET),dongle)
$(error Unknown TARGET. Choose controller or dongle)
endif
endif

CFLAGS := -std=gnu99 -O2 -fshort-enums -fshort-wchar -fpack-struct \
          -ffunction-sections -fdata-sections -finline-small-functions -fms-extensions
# SDK headers are system headers, so their warnings stay out of this build.
CPPFLAGS := -DMCU_CORE_B80=1 -I$(TARGET) -Icommon -isystem $(DRIVERS) -isystem $(DRIVERS)/lib/include \
            -isystem $(F5_SDK)/common -isystem $(CALIB)
# The SDK's startup code turns off programming through USB D+ unless told
# not to. Without a debug pin that is the only way to reflash a dead device.
ASFLAGS := -DMCU_STARTUP_FLASH -DDP_THROUGH_SWIRE_DIS=0

CONFIG := Makefile tools/toolchain.env $(wildcard local.mk) $(TARGET)/target.mk
include $(TARGET)/target.mk

# Say what is missing before make reports a rule it cannot find.
# The main MCU's firmware uses none of these tools.
NO_TOOLS_GOALS := help doctor venv format format-check clean main check-main lint-main diff-main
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

.PHONY: all help doctor both controller dongle inspect verify clean
.PHONY: check check-both check-controller check-dongle compile-commands lint lint-both
.PHONY: venv test format format-check pinned-format images check-all main check-main lint-main diff-main dist
all: $(IMAGE).bin

help:
	@echo "Setup"
	@echo "  make doctor            Check that the SDK, compilers and Python packages are in place"
	@echo "  make venv              Install the test packages and clang-format into work/venv"
	@echo "Build"
	@echo "  make -j4 images        Build all three images"
	@echo "  make main              Build the main MCU's image into $(OUT)/main"
	@echo "  make controller        Build one Telink image into $(OUT); dongle is the other"
	@echo "  make -j4 both          Build the two Telink images"
	@echo "  make -j4 dist          Build all three images and collect the release files in $(OUT)/dist"
	@echo "  make inspect           Write disassembly and symbols for TARGET"
	@echo "  make clean             Remove the build products of all three images"
	@echo "Test"
	@echo "  make verify            Check the headers, CRCs and memory layout of the Telink images"
	@echo "  make -j4 check-all     Run every test on all three images"
	@echo "  make check-main        Check and test the main MCU's image"
	@echo "  make diff-main         Compare the main MCU's image with the factory one"
	@echo "  make -j4 check-both    Test both Telink images, then the link between them"
	@echo "  make check-controller  Run every test on one image; check-dongle is the other"
	@echo "  make test T=update     Run tests/test_update.py alone on TARGET"
	@echo "Source"
	@echo "  make format            Rewrite the C sources with clang-format"
	@echo "  make format-check      Fail if clang-format would change a source"
	@echo "  make lint-both         Run clang-tidy on both Telink targets"
	@echo "  make lint-main         Run GCC's analyzer and clang-tidy on the main MCU's sources"
	@echo "  make compile-commands  Write compile_commands.json for clangd and CLion"
	@echo "Variables"
	@echo "  TARGET=controller      Which image a per-target goal works on, or dongle"
	@echo "  OUT=out                Where the build products go"
	@echo "  local.mk               Untracked settings of this machine, such as F5_TOOLS"

doctor:
	@CROSS="$(CROSS)" F5_TOOLS="$(F5_TOOLS)" HOSTCC="$(HOSTCC)" PYTHON="$(PYTHON)" CLANG_TIDY="$(CLANG_TIDY)" \
		CLANG_FORMAT="$(CLANG_FORMAT)" sh tools/doctor.sh

venv:
	$(SYSTEM_PYTHON) -m venv work/venv
	$(VENV_PYTHON) -m pip install -r tests/requirements.txt clang-format==$(F5_CLANG_FORMAT_VERSION)

images: both main
check-all: check-both check-main

# main/Makefile runs in its own directory, so it gets the paths in full. A bare
# name such as python3 stays as it is. The plus signs pass make's jobs on.
full_path = $(if $(findstring /,$(1)),$(abspath $(1)),$(1))
MAIN_MAKE = $(MAKE) -C main OUT="$(abspath $(OUT))/main" F5_TOOLS="$(abspath $(F5_TOOLS))" \
            PYTHON="$(call full_path,$(PYTHON))" HOSTCC="$(HOSTCC)" CLANG_TIDY="$(CLANG_TIDY)" \
            DYNAMIC_LIGHTING="$(DYNAMIC_LIGHTING)"
main:
	+$(MAIN_MAKE) all

check-main:
	+$(MAIN_MAKE) verify check

lint-main:
	+$(MAIN_MAKE) lint

# The factory image to compare with is built once, from its tag, and kept. It
# depends on nothing, because the tag does not move.
REFERENCE := work/main-reconstruction-v1.elf
$(REFERENCE):
	F5_TOOLS="$(F5_TOOLS)" sh tools/reference.sh $@

diff-main: $(REFERENCE)
	+$(MAIN_MAKE) diff REF_ELF="$(abspath $(REFERENCE))"

# The files of a GitHub release. The names carry no version, so that a link to
# the latest release keeps working.
DIST := $(OUT)/dist
dist: images
	rm -rf "$(DIST)"
	mkdir -p "$(DIST)"
	cp "$(OUT)/main/main.bin" "$(DIST)/F5-Main.bin"
	cp "$(OUT)/controller/F5-RF-dev.bin" "$(DIST)/F5-RF.bin"
	cp "$(OUT)/dongle/F5-Dongle-dev.bin" "$(DIST)/F5-Dongle.bin"
	cp LICENSE NOTICE "$(DIST)"
	cd "$(DIST)" && sha256sum *.bin > SHA256SUMS

both: controller dongle
controller dongle:
	$(MAKE) TARGET=$@ all

verify: both
	F5_TARGET=controller OUT="$(OUT)" $(PYTHON) -B tests/test_image.py
	F5_TARGET=dongle OUT="$(OUT)" $(PYTHON) -B tests/test_image.py

check-both: check-controller check-dongle
	F5_TARGET=dongle OUT="$(OUT)" $(PYTHON) -B tests/test_link.py

check-controller check-dongle:
	$(MAKE) TARGET=$(@:check-%=%) check

check: all
	F5_TARGET=$(TARGET) OUT="$(OUT)" $(PYTHON) -B tests/check.py

# One test file on its own. Most run on either image; test_link.py needs both
# built and TARGET=dongle.
TESTS := $(patsubst tests/test_%.py,%,$(wildcard tests/test_*.py))
ifneq ($(filter test,$(MAKECMDGOALS)),)
ifeq ($(filter $(T),$(TESTS)),)
$(error Name a test, as in "make test T=update TARGET=dongle". The tests are: $(TESTS))
endif
endif
test: all
	F5_TARGET=$(TARGET) OUT="$(OUT)" $(PYTHON) -B tests/test_$(T).py

FORMATTED := $(wildcard common/*.[ch] controller/*.[ch] dongle/*.[ch] tools/*.c main/*/*.[ch] \
                      main/tests/*/*.[ch])
# A venv from before the pin was added or moved must not format. A clang-format
# named with CLANG_FORMAT is taken as it is.
pinned-format:
ifeq ($(CLANG_FORMAT),$(VENV_CLANG_FORMAT))
	@"$(CLANG_FORMAT)" --version 2>/dev/null | grep -qwF "$(F5_CLANG_FORMAT_VERSION)" || \
		{ echo "No clang-format $(F5_CLANG_FORMAT_VERSION) in work/venv. Run make venv, or pass CLANG_FORMAT=" >&2; exit 1; }
endif

format: pinned-format
	$(CLANG_FORMAT) -i $(FORMATTED)

format-check: pinned-format
	$(CLANG_FORMAT) --dry-run --Werror $(FORMATTED)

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
	$(CROSS)gcc $(CPPFLAGS) $(CFLAGS) -Werror=implicit-function-declaration -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.S $(CONFIG) | $(BUILD)
	$(CROSS)gcc $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d)

# The SDK sources are built as they are. Only this project is held to warnings.
$(addprefix $(BUILD)/,$(addsuffix .o,$(basename $(notdir $(SOURCES))))): CFLAGS += -Wall -Wextra -Werror

$(IMAGE).elf: $(OBJECTS) $(SDK_LIB) $(LINK_SCRIPT)
	$(CROSS)ld --gc-sections -T $(LINK_SCRIPT) -Map=$(IMAGE).map -o $@ $(OBJECTS) $(SDK_LIB)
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
	rm -rf "$(OUT)/controller" "$(OUT)/dongle" "$(OUT)/main" "$(DIST)"
