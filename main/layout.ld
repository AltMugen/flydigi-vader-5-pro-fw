ENTRY(Reset_Handler)
INCLUDE imports.ld

/* Keep library entry points until all their callers have been recovered. */
EXTERN(__aeabi_fsub __aeabi_fmul __aeabi_fdiv __aeabi_fcmpgt __aeabi_f2iz __aeabi_f2uiz)
EXTERN(__aeabi_ldivmod __aeabi_uldivmod __popcountsi2)
EXTERN(printf puts snprintf vsnprintf memcmp memmove memset strncmp strncpy)
EXTERN(strcmp memcpy strlen)
EXTERN(easyflash_init ef_get_env_blob ef_del_env ef_set_env_blob)

_sidata = 0x080361e0;
_sdata = 0x20000000;
_edata = 0x200043a8;
_sbss = _edata;
_ebss = 0x2000d94c;
_heap_start = 0x20009db8;
_heap_end = 0x2000a130;
_estack = _heap_end + 2048;

SECTIONS
{
    .vectors 0x08005000 : { KEEP(*(.isr_vector)) }
    .startup 0x08010000 : {
        *reset.o(.text*)
        KEEP(*syscalls.o(.text*))
    }
    .main 0x080115b0 : { *main.o(.text*) }
    .pins 0x08012d10 : { KEEP(*/system/pins.o(.text*)) }
    .easyflash 0x0801472c : {
        *easyflash.o(.text*)
        *ef_env.o(.text*)
        *region.o(.text*)
        */storage/port.o(.text*)
        *ef_utils.o(.text*)
    }
    .protocol 0x0801dd64 : {
        KEEP(*init.o(.text*))
        KEEP(*frame.o(.text*))
        KEEP(*dispatch.o(.text*))
    }
    .injection 0x0801ff80 : { KEEP(*/protocol/injection.o(.text*)) }
    .snapshot 0x08020730 : { KEEP(*/protocol/snapshot.o(.text*)) }
    .storage_keys 0x0802312c : { KEEP(*keys.o(.text*)) }
    .presets 0x08023d1c : {
        KEEP(*/storage/profile.o(.text*))
        KEEP(*/lighting/presets.o(.text*))
    }
    .runtime 0x0802e42c : {
        *libgcc.a:*(.text*)
        *libc_nano.a:*(.text*)
    }
    .rodata 0x08030240 : {
        KEEP(*/system/pins.o(.rodata*))
        KEEP(*/haptics/pulses.o(.rodata*))
        KEEP(*/mapping/lengths.o(.rodata*))
        KEEP(*/system/transitions.o(.rodata*))
        *easyflash.o(.rodata*)
        *ef_env.o(.rodata*)
        *ef_utils.o(.rodata*)
        KEEP(*/usb/descriptors.o(.rodata*))
        KEEP(*/usb/regions.o(.rodata*))
        KEEP(*/input/battery.o(.rodata*))
        KEEP(*/input/calibration_messages.o(.rodata*))
        KEEP(*/input/calibration_defaults.o(.rodata*))
        KEEP(*/input/radius.o(.rodata*))
        KEEP(*/input/rebound_messages.o(.rodata*))
        KEEP(*/input/combo_messages.o(.rodata*))
        KEEP(*/input/shortcuts.o(.rodata*))
        KEEP(*/input/remap_messages.o(.rodata*))
        KEEP(*/input/shortcut_map.o(.rodata*))
        KEEP(*/input/trigger_defaults.o(.rodata*))
        KEEP(*/haptics/curves.o(.rodata*))
        KEEP(*/haptics/samples.o(.rodata*))
        KEEP(*/haptics/effects.o(.rodata*))
        KEEP(*/haptics/selection.o(.rodata*))
        KEEP(*/haptics/levels.o(.rodata*))
        KEEP(*/protocol/transfer_messages.o(.rodata*))
        KEEP(*/protocol/keyboard.o(.rodata*))
        KEEP(*/protocol/identity.o(.rodata*))
        KEEP(*/protocol/device_messages.o(.rodata*))
        KEEP(*/input/buttons.o(.rodata*))
        KEEP(*/protocol/event_messages.o(.rodata*))
        KEEP(*/protocol/injection.o(.rodata*))
        KEEP(*/protocol/snapshot.o(.rodata*))
        KEEP(*/storage/profile_messages.o(.rodata*))
        KEEP(*/storage/fallback.o(.rodata*))
        KEEP(*/storage/keys.o(.rodata*))
        KEEP(*/storage/defaults.o(.rodata*))
        KEEP(*/storage/profile.o(.rodata*))
        KEEP(*/lighting/presets.o(.rodata*))
        KEEP(*/protocol/mode_messages.o(.rodata*))
        KEEP(*/protocol/modes.o(.rodata*))
        KEEP(*/lighting/palette.o(.rodata*))
        KEEP(*/lighting/animation.o(.rodata*))
        KEEP(*/system/power_modes.o(.rodata*))
        KEEP(*/mapping/version.o(.rodata*))
        KEEP(*/mapping/errors.o(.rodata*))
        KEEP(*/mapping/sectors.o(.rodata*))
        *(.rodata*)
        . = ALIGN(4);
    }
    .ARM.exidx : { *(.ARM.exidx*) }
    .backup 0x200031e4 : AT(_sidata + 0x31e4) { *region.o(.data*) }
    .data 0x2000434c : AT(0x0803a52c) { *(.data*) }
    .heap_ptr _sbss (NOLOAD) : { *syscalls.o(.bss*) }
    .storage 0x20004ab4 (NOLOAD) : {
        *easyflash.o(.bss*)
        *ef_env.o(.bss*)
    }
    .commands 0x200064b0 (NOLOAD) : { *dispatch.o(.bss*) }
    .lib_ram 0x20009c6c (NOLOAD) : { *(.bss* COMMON) }
}
