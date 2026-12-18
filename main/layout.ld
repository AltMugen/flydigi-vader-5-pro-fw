ENTRY(Reset_Handler)
INCLUDE imports.ld

/* Keep library entry points until all their callers have been recovered. */
EXTERN(__aeabi_fsub __aeabi_fmul __aeabi_fdiv __aeabi_fcmpgt __aeabi_f2iz __aeabi_f2uiz)
EXTERN(__aeabi_ldivmod __aeabi_uldivmod __popcountsi2)
EXTERN(printf puts snprintf vsnprintf memcmp memmove memset strncmp strncpy)
EXTERN(strcmp memcpy strlen)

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
    .protocol 0x0801dd64 : {
        KEEP(*init.o(.text*))
        KEEP(*frame.o(.text*))
        KEEP(*dispatch.o(.text*))
    }
    .runtime 0x0802e42c : {
        *libgcc.a:*(.text*)
        *libc_nano.a:*(.text*)
    }
    .constants 0x080361a4 : { *(.rodata*) }
    .data 0x2000434c : AT(0x0803a52c) { *(.data*) }
    .heap_ptr _sbss (NOLOAD) : { *syscalls.o(.bss*) }
    .commands 0x200064b0 (NOLOAD) : { *dispatch.o(.bss*) }
    .lib_ram 0x20009c6c (NOLOAD) : { *(.bss* COMMON) }
    /DISCARD/ : { *(.ARM.exidx* .ARM.extab*) }
}
