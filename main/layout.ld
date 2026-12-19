/* The application slot ends at 0x08040000. The loader enters via the
 * vector table below the main code. This image uses the first 64 KiB of RAM. */
ENTRY(Reset_Handler)

MEMORY
{
    VECTORS (rx)  : ORIGIN = 0x08005000, LENGTH = 44K
    FLASH   (rx)  : ORIGIN = 0x08010000, LENGTH = 192K
    RAM     (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

/* Keep the executable and writable SRAM segments distinct. */
PHDRS
{
    vectors PT_LOAD;
    flash   PT_LOAD;
    code    PT_LOAD;
    data    PT_LOAD;
}

SECTIONS
{
    .vectors : { KEEP(*(.isr_vector)) } > VECTORS :vectors

    .text :
    {
        *(.text*)
        *(.to_ram)
    } > FLASH :flash

    .rodata :
    {
        */system/pins.o(.rodata*)
        */input/calibration.o(.rodata*)
        */input/actions.o(.rodata)
        */input/remap.o(.rodata)
        */storage/device.o(.rodata)
        */system/sleep.o(.rodata)
        */mapping/output.o(.rodata)
        */mapping/curve_profile.o(.rodata*)
        */system/transitions.o(.rodata*)
        *easyflash.o(.rodata*)
        *ef_env.o(.rodata*)
        *ef_utils.o(.rodata*)
        */usb/descriptors.o(.rodata*)
        */usb/regions.o(.rodata*)
        */input/battery.o(.rodata*)
        */input/calibration_messages.o(.rodata*)
        */input/calibration_defaults.o(.rodata*)
        */input/radius.o(.rodata*)
        */input/rebound_messages.o(.rodata*)
        */mapping/handler.o(.rodata.mapping_reload*)
        */input/home.o(.rodata*)
        */mapping/handler.o(.rodata*)
        */mapping/patch.o(.rodata*)
        */input/combo_messages.o(.rodata*)
        */input/shortcuts.o(.rodata*)
        */input/remap.o(.rodata*)
        */haptics/defaults.o(.rodata*)
        */haptics/bands.o(.rodata*)
        */haptics/waveform.o(.rodata*)
        */haptics/effects.o(.rodata*)
        */haptics/selection.o(.rodata*)
        */haptics/levels.o(.rodata*)
        */protocol/transfer.o(.rodata*)
        */protocol/keyboard.o(.rodata*)
        */protocol/companion.o(.rodata*)
        */protocol/device.o(.rodata*)
        */protocol/profiles.o(.rodata*)
        */protocol/output.o(.rodata*)
        */protocol/factory.o(.rodata*)
        */protocol/key_events.o(.rodata*)
        */input/buttons.o(.rodata*)
        */protocol/injection.o(.rodata*)
        */protocol/snapshot.o(.rodata*)
        */protocol/legacy.o(.rodata*)
        */storage/device.o(.rodata*)
        */storage/changes.o(.rodata*)
        */storage/lighting.o(.rodata*)
        */storage/sleep.o(.rodata*)
        */storage/keys.o(.rodata*)
        */storage/profile.o(.rodata*)
        */lighting/presets.o(.rodata*)
        */protocol/mode_messages.o(.rodata*)
        */protocol/modes.o(.rodata*)
        */lighting/palette.o(.rodata*)
        */system/pairing.o(.rodata*)
        */haptics/test.o(.rodata*)
        */lighting/animation.o(.rodata*)
        */system/sequence.o(.rodata*)
        */system/power_modes.o(.rodata*)
        */mapping/version.o(.rodata*)
        */mapping/errors.o(.rodata.error_config_short)
        */mapping/config.o(.rodata*)
        */mapping/errors.o(.rodata*)
        */mapping/sectors.o(.rodata*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .ARM.exidx : { *(.ARM.exidx*) } > FLASH

    /* Reset copies executable code and initialized data in one pass. */
    .ramfunc :
    {
        _sdata = .;
        KEEP(*(.ramfunc))
        *(.to_flash)
    } > RAM AT> FLASH :code
    _sidata = LOADADDR(.ramfunc);

    .data :
    {
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT> FLASH :data

    .bss (NOLOAD) :
    {
        _sbss = .;
        */startup/syscalls.o(.bss*)
        */driver/delay.o(.bss*)
        */system/boot.o(.bss*)
        */system/scheduler.o(.bss*)
        */system/state.o(.bss*)
        */system/status.o(.bss*)
        */system/timebase.o(.bss*)
        */startup/interrupts.o(.bss*)
        */driver/adc.o(.bss*)
        */driver/pins.o(.bss*)
        */haptics/tone.o(.bss.right_buffer .bss.left_buffer)
        */driver/pwm.o(.bss*)
        */driver/interval.o(.bss*)
        */driver/half_duplex.o(.bss*)
        */driver/serial.o(.bss*)
        */driver/spi.o(.bss*)
        */driver/monitor.o(.bss*)
        */driver/imu.o(.bss*)
        */driver/motors.o(.bss*)
        *easyflash.o(.bss*)
        *ef_env.o(.bss*)
        */usb/standard.o(.bss*)
        */usb/control.o(.bss*)
        */usb/transfer.o(.bss*)
        */usb/hardware.o(.bss*)
        */usb/reports.o(.bss*)
        */usb/power.o(.bss*)
        */usb/features.o(.bss*)
        */input/process.o(.bss*)
        */input/gauge.o(.bss*)
        */input/controls.o(.bss*)
        */input/calibration.o(.bss.gyro_data .bss.stick_data)
        */input/calibration_update.o(.bss*)
        */input/calibration.o(.bss*)
        */mapping/handler.o(.bss*)
        */mapping/requests.o(.bss*)
        */input/combo.o(.bss*)
        */input/actions.o(.bss*)
        */input/remap.o(.bss*)
        */haptics/engine.o(.bss*)
        */haptics/pulse.o(.bss*)
        */haptics/stats.o(.bss*)
        */haptics/stream.o(.bss*)
        */haptics/bands.o(.bss*)
        */haptics/rumble.o(.bss*)
        */haptics/duty.o(.bss*)
        */haptics/playback.o(.bss*)
        */haptics/grips.o(.bss*)
        */haptics/tone.o(.bss*)
        */protocol/controller.o(.bss*)
        */protocol/signals.o(.bss*)
        */protocol/transfer.o(.bss.transfer)
        */protocol/keyboard.o(.bss*)
        */protocol/link.o(.bss*)
        */protocol/transport.o(.bss*)
        */protocol/buffers.o(.bss*)
        */protocol/dispatch.o(.bss*)
        */protocol/output.o(.bss*)
        */protocol/factory.o(.bss*)
        */protocol/notices.o(.bss*)
        */protocol/key_events.o(.bss*)
        */protocol/keyboard_state.o(.bss*)
        */protocol/snapshot.o(.bss*)
        */protocol/legacy.o(.bss*)
        */storage/device.o(.bss*)
        */storage/changes.o(.bss*)
        */storage/lighting.o(.bss*)
        */protocol/mode_control.o(.bss*)
        */lighting/indication.o(.bss*)
        */protocol/feedback.o(.bss*)
        */protocol/dock_serial.o(.bss*)
        */protocol/dock.o(.bss*)
        */system/factory.o(.bss*)
        */haptics/test.o(.bss*)
        */lighting/display.o(.bss*)
        */system/sequence.o(.bss*)
        */system/power_poll.o(.bss*)
        */system/power_modes.o(.bss*)
        */system/power_state.o(.bss*)
        */system/requests.o(.bss*)
        */system/companion_power.o(.bss*)
        */system/wake.o(.bss*)
        . = ALIGN(4);
        */system/sleep.o(.bss*)
        */system/sleep_policy.o(.bss*)
        */mapping/engine.o(.bss*)
        */mapping/output.o(.bss*)
        */mapping/index.o(.bss*)
        */mapping/config.o(.bss*)
        */mapping/runtime.o(.bss*)
        */mapping/motion.o(.bss*)
        */mapping/curves.o(.bss*)
        *.a:*(.bss* COMMON)
        . = ALIGN(8);

        /* _sbrk has 888 bytes below the 2 KiB stack in the release image. */
        _heap_start = .;
        . += 888;
        _heap_end = .;
        . += 2K;
        _estack = .;

        /* Reset clears the profile and upload buffers above the stack too. */
        */protocol/profiles.o(.bss*)
        */protocol/transfer.o(.bss.uploads)
        . = ALIGN(4);
        _ebss = .;
    } > RAM :data
}
