# Main MCU, Flydigi Vader 5 Pro 7.2.2.8
.DELETE_ON_ERROR:

CROSS ?= arm-none-eabi-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
MH_CC ?= ../../gcc10/bin/arm-none-eabi-gcc
PYTHON ?= python3
OUT ?= out
REFERENCE ?= ../../OTA_F5_MH2113_Refactor_V7228_1130.bin
EF_DIR ?= ../../EasyFlash/easyflash
ST_DIR ?= ../../STM32F10x/Libraries
CMSIS := $(ST_DIR)/CMSIS/CM3
SPL := $(ST_DIR)/STM32F10x_StdPeriph_Driver
CPU := -mcpu=cortex-m3 -mthumb
OPT := -O2
CFLAGS = $(CPU) -std=gnu11 $(OPT) -ffunction-sections -fdata-sections -Wall -I. --specs=nano.specs
CFLAGS += -DSTM32F10X_XL -DUSE_STDPERIPH_DRIVER -Idriver -I$(SPL)/inc \
          -I$(CMSIS)/CoreSupport -I$(CMSIS)/DeviceSupport/ST/STM32F10x
LDFLAGS := $(CPU) -nostdlib -Wl,--gc-sections -T layout.ld

# Link in firmware order. Flash and SRAM code follow the same module list.
MODULES := startup/reset startup/syscalls spl/stm32f10x_adc spl/stm32f10x_dma \
           spl/stm32f10x_exti spl/stm32f10x_flash spl/stm32f10x_gpio spl/stm32f10x_iwdg \
           spl/stm32f10x_pwr driver/clock spl/stm32f10x_spi driver/timer spl/stm32f10x_tim \
           driver/aux driver/uart spl/stm32f10x_usart spl/misc
MODULES += driver/system driver/clock_init driver/delay startup/main system/boot \
           system/scheduler system/state system/status system/actions system/transitions \
           system/select mapping/patch system/timebase system/board system/hardware \
           system/peripherals system/spi system/timers system/serial startup/interrupts
MODULES += driver/adc driver/pins system/pins driver/pwm driver/interval driver/half_duplex \
           driver/serial driver/spi driver/monitor driver/imu driver/motor_pwm driver/motors
MODULES += easyflash/easyflash easyflash/ef_env storage/port easyflash/ef_utils
MODULES += usb/standard usb/control usb/transfer usb/io usb/hardware usb/descriptors \
           usb/regions usb/hid usb/reports usb/power usb/image usb/features
MODULES += input/debounce input/process input/gauge input/filter input/calibration_update \
           input/gyro_filter input/stick_filter input/battery input/calibration_messages \
           input/calibration_defaults input/radius input/rebound_filter input/compensation \
           protocol/queue input/motion input/controls input/calibration input/gyro \
           input/stick input/rebound input/triggers input/rebound_messages mapping/handler \
           mapping/requests mapping/frame input/home input/turbo input/actions input/combo \
           input/combo_messages input/shortcuts input/remap input/mode
MODULES += haptics/channels haptics/defaults haptics/engine haptics/pulse haptics/commands \
           haptics/stats haptics/stream haptics/bands haptics/waveform haptics/rumble \
           haptics/duty haptics/playback haptics/effects haptics/selection haptics/motor \
           haptics/triggers haptics/grips haptics/tone
MODULES += protocol/controller protocol/signals protocol/blob haptics/levels \
           protocol/transfer protocol/keyboard protocol/routes protocol/link \
           protocol/transport protocol/buffers protocol/companion protocol/reports \
           protocol/init protocol/frame protocol/dispatch protocol/device protocol/profiles \
           protocol/output protocol/power protocol/factory protocol/settings \
           protocol/notices protocol/key_events input/buttons protocol/injection \
           protocol/keyboard_state protocol/snapshot protocol/legacy
MODULES += storage/device storage/changes storage/lighting storage/sleep storage/keys \
           storage/cache storage/convert storage/records storage/profile
MODULES += lighting/presets protocol/mode_select system/events protocol/reserved \
           protocol/test_mode protocol/wake protocol/mode_control lighting/indication \
           protocol/mode_messages protocol/modes lighting/palette protocol/feedback \
           protocol/dock_serial protocol/dock protocol/dock_commands system/pairing \
           system/factory haptics/test protocol/board_report lighting/display protocol/board \
           lighting/animation
MODULES += system/sequence system/power_poll system/power_modes system/power_state \
           system/requests system/power system/companion_power system/sleep system/wake \
           system/sleep_policy
MODULES += mapping/version mapping/merge mapping/transform mapping/interpolate \
           mapping/engine mapping/output mapping/profiling mapping/stages mapping/index \
           mapping/errors mapping/config mapping/sectors mapping/edit mapping/xmul \
           mapping/runtime mapping/buttons mapping/events mapping/holds mapping/actions \
           mapping/activation mapping/result mapping/bindings mapping/macros mapping/turbo \
           mapping/turbo_owners mapping/layers mapping/motion mapping/zone_actions \
           mapping/zones mapping/geometry mapping/curves mapping/curve_state mapping/curve \
           mapping/curve_profile mapping/defaults
MODULES += startup/bridges driver/pll
OBJECTS := $(addprefix $(OUT)/,$(MODULES:=.o))
ELF := $(OUT)/main.elf
BIN := $(OUT)/main.bin
SHA256 := 16f5c6e953fa14758bc337e9f61c5ecad75dd7a01918b7a72a66763d82a542db

.PHONY: all verify compare
all: $(BIN)

verify: $(BIN)
	@printf '%s  %s\n' "$(SHA256)" "$<" | sha256sum --check -

compare: verify
	cmp "$(BIN)" "$(REFERENCE)"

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

# The diagnostic messages include the original __FILE__ value.
EF_SRC := D:/work/MH2103/F5_MH2113_actor_rewrite/Firmware/Driver/easyflash/src
FLASH_OBJECTS := $(filter $(OUT)/storage/% $(OUT)/easyflash/%,$(OBJECTS))
$(FLASH_OBJECTS) $(OUT)/system/board.o: CFLAGS += -Istorage -I$(EF_DIR)/inc
$(OUT)/easyflash/%.o: $(EF_DIR)/src/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fmacro-prefix-map=$(EF_DIR)/src=$(EF_SRC) -MMD -MP -c $< -o $@

# This release omits one debug message but keeps the original assertion line numbers.
$(OUT)/easyflash/ef_env.o: $(EF_DIR)/src/ef_env.c Makefile
	@mkdir -p $(@D)
	sed '/EF_DEBUG("ENV start address/s/.*//' $< > $(@D)/ef_env.c
	$(CC) $(CFLAGS) -fmacro-prefix-map=$(@D)=$(EF_SRC) -MMD -MP -c $(@D)/ef_env.c -o $@

# The PLL helper in libmh2103_gnu10.a was built separately from the application.
$(OUT)/driver/pll.o: CC := $(MH_CC)
$(OUT)/driver/pll.o: OPT := -O1

$(OUT)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/%.o: %.S Makefile
	@mkdir -p $(@D)
	$(CC) $(CPU) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d)

.PHONY: check
check: verify
	@set -e; for test in tests/test_*.py; do $(PYTHON) -B "$$test" "$(ELF)"; done
