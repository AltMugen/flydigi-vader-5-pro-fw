# Firmware of the Flydigi Vader 5 Pro: the main MCU in main/, the controller's
# radio and the USB receiver in telink/. Each part has a Makefile of its own,
# which builds and tests it. This one runs them with the paths of the machine
# and has the same goals for all three images. TARGET names one of them.
SHELL := sh
.DELETE_ON_ERROR:
.DEFAULT_GOAL := build

# local.mk is this machine's own settings and is not tracked. It can set any
# variable below, for example F5_TOOLS := ../vader-toolchain.
-include local.mk
include tools/toolchain.env

# tools/setup.sh and tools/setup.ps1 install the SDK and compilers here.
F5_TOOLS ?= work/toolchain
F5_SDK ?= $(F5_TOOLS)/sdk/$(F5_SDK_VERSION)
F5_BIN ?= $(F5_TOOLS)/tc32/bin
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

OUT ?= out
ifeq ($(strip $(OUT)),)
$(error OUT is empty)
endif

TELINK := controller dongle
EVERY := main $(TELINK)
TARGET ?=
ifneq ($(filter-out main $(TELINK),$(TARGET)),)
$(error Unknown TARGET. Choose main, controller or dongle)
endif
CHOSEN := $(or $(TARGET),$(EVERY))
# One file of tests is one image's. For diff, T names a suite of the main MCU.
ifneq ($(and $(T),$(filter check,$(MAKECMDGOALS))),)
ifneq ($(words $(CHOSEN)),1)
$(error T names a file of tests of one image. Say which, as in "make check TARGET=dongle T=update")
endif
endif

# The Makefiles of the parts run in their own directories, so they get the
# paths in full. A bare name such as python3 stays as it is. The plus signs
# pass make's jobs on.
full_path = $(if $(findstring /,$(1)),$(abspath $(1)),$(1))
PART_MAKE = $(MAKE) -C $(1) F5_TOOLS="$(abspath $(F5_TOOLS))" PYTHON="$(call full_path,$(PYTHON))" \
            HOSTCC="$(HOSTCC)" CLANG_TIDY="$(CLANG_TIDY)"
MAIN_MAKE = $(call PART_MAKE,main) OUT="$(abspath $(OUT))/main" DYNAMIC_LIGHTING="$(DYNAMIC_LIGHTING)"
TELINK_MAKE = $(call PART_MAKE,telink) OUT="$(abspath $(OUT))" F5_SDK="$(abspath $(F5_SDK))" \
              F5_BIN="$(abspath $(F5_BIN))"

each = $(addprefix $(1)-,$(CHOSEN))
STEPS := build verify check lint
.PHONY: help doctor venv $(STEPS) $(foreach step,$(STEPS),$(addprefix $(step)-,main $(TELINK)))
.PHONY: check-link diff functions inspect compile-commands dist format format-check pinned-format clean

help:
	@echo "Setup"
	@echo "  make doctor            Check that the SDK, compilers and Python packages are in place"
	@echo "  make venv              Install the test packages and clang-format into work/venv"
	@echo "Build"
	@echo "  make -j4               Build the images into $(OUT): main, controller and dongle"
	@echo "  make -j4 dist          Build all three and collect the release files in $(OUT)/dist"
	@echo "  make inspect TARGET=dongle  Write disassembly and symbols of a Telink image"
	@echo "  make clean             Remove the build products of all three images"
	@echo "Test"
	@echo "  make verify            Check the headers, CRCs and memory layout of the images"
	@echo "  make -j4 check         Run every test, and the link between the two Telink images"
	@echo "  make check TARGET=main T=storage  Run one file of an image's tests; K=cache picks tests by name"
	@echo "  make -j16 diff         Compare the main MCU's image with the factory one"
	@echo "  make -j16 diff T=pass  Run one suite of the comparison, in parallel parts"
	@echo "  make diff ACCEPT=DV-1  Record what differs under that entry of divergences.toml"
	@echo "  make functions OLD_ELF=before.elf  List the main MCU's functions that a change altered"
	@echo "Source"
	@echo "  make format            Rewrite the C sources with clang-format"
	@echo "  make format-check      Fail if clang-format would change a source"
	@echo "  make lint              Run the analyzers on the sources of the images"
	@echo "  make compile-commands  Write compile_commands.json of all three images for clangd and CLion"
	@echo "Variables"
	@echo "  TARGET=main            One image for build, verify, check and lint: main, controller or dongle"
	@echo "  OUT=out                Where the build products go"
	@echo "  local.mk               Untracked settings of this machine, such as F5_TOOLS"

doctor:
	@CROSS="$(abspath $(F5_BIN))/tc32-elf-" F5_TOOLS="$(F5_TOOLS)" F5_SDK="$(F5_SDK)" F5_BIN="$(F5_BIN)" \
		HOSTCC="$(HOSTCC)" PYTHON="$(PYTHON)" CLANG_TIDY="$(CLANG_TIDY)" CLANG_FORMAT="$(CLANG_FORMAT)" \
		sh tools/doctor.sh

venv:
	$(SYSTEM_PYTHON) -m venv work/venv
	$(VENV_PYTHON) -m pip install -r tools/requirements.txt clang-format==$(F5_CLANG_FORMAT_VERSION)

build: $(call each,build)
verify: $(call each,verify)
# test_link.py runs the two Telink images against each other.
check: $(call each,check) $(if $(filter-out $(CHOSEN),$(TELINK)),,check-link)

build-main:
	+$(MAIN_MAKE) all
verify-main:
	+$(MAIN_MAKE) verify
check-main:
	+$(MAIN_MAKE) verify check
lint-main:
	+$(MAIN_MAKE) lint

$(addprefix build-,$(TELINK)): build-%:
	+$(TELINK_MAKE) TARGET=$* all
$(addprefix verify-,$(TELINK)): verify-%:
	+$(TELINK_MAKE) TARGET=$* verify
$(addprefix check-,$(TELINK)): check-%:
	+$(TELINK_MAKE) TARGET=$* check
check-link: $(addprefix check-,$(TELINK))
	+$(TELINK_MAKE) link

# Both Telink images write compile_commands.json to lint, so they take turns.
$(addprefix lint-,$(TELINK)): lint-%:
	+$(TELINK_MAKE) TARGET=$* lint
lint-controller: $(filter lint-dongle,$(call each,lint))
lint: $(call each,lint)

# The factory image to compare with is built once, from its tag, and kept. It
# depends on nothing, because the tag does not move.
REFERENCE := work/main-reconstruction-v1.elf
$(REFERENCE):
	F5_TOOLS="$(F5_TOOLS)" sh main/tools/reference.sh $@

diff: $(REFERENCE)
	+$(MAIN_MAKE) diff REF_ELF="$(abspath $(REFERENCE))"

functions:
	+$(MAIN_MAKE) functions

# The disassembly and symbols of a Telink image, the controller's when TARGET
# names none.
ONE_TELINK := $(or $(filter $(TELINK),$(TARGET)),controller)
inspect:
	+$(TELINK_MAKE) TARGET=$(ONE_TELINK) inspect

# All three images. TARGET=dongle shows the sources that the two Telink
# images share as the receiver builds them.
compile-commands:
	+$(TELINK_MAKE) TARGET=$(ONE_TELINK) compile-commands
	+$(MAIN_MAKE) compile-commands

# The files of a GitHub release. The names carry no version, so that a link to
# the latest release keeps working.
DIST := $(OUT)/dist
dist: build-main $(addprefix build-,$(TELINK))
	rm -rf "$(DIST)"
	mkdir -p "$(DIST)"
	cp "$(OUT)/main/main.bin" "$(DIST)/F5-Main.bin"
	cp "$(OUT)/controller/F5-RF-dev.bin" "$(DIST)/F5-RF.bin"
	cp "$(OUT)/dongle/F5-Dongle-dev.bin" "$(DIST)/F5-Dongle.bin"
	cp LICENSE NOTICE "$(DIST)"
	cd "$(DIST)" && sha256sum *.bin > SHA256SUMS

FORMATTED := $(wildcard telink/common/*.[ch] telink/controller/*.[ch] telink/dongle/*.[ch] \
                      telink/tools/*.c main/*/*.[ch] main/tests/*/*.[ch])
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

clean:
	rm -rf "$(OUT)/controller" "$(OUT)/dongle" "$(OUT)/main" "$(DIST)"
