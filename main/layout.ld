/* The application slot runs from 0x08005000 to 0x08040000. The boot code
 * below it takes the stack pointer and the reset vector from the first two
 * words of the slot. This image uses the first 64 KiB of RAM. */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH   (rx)  : ORIGIN = 0x08005000, LENGTH = 236K
    RAM     (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

/* Keep the executable and writable SRAM segments distinct. */
PHDRS
{
    flash   PT_LOAD;
    code    PT_LOAD;
    data    PT_LOAD;
}

SECTIONS
{
    .vectors : { KEEP(*(.isr_vector)) } > FLASH :flash

    .text :
    {
        *(EXCLUDE_FILE(*libgcc.a:_aeabi_ldivmod.o *libgcc.a:_udivmoddi4.o) .text*)
    } > FLASH

    .rodata :
    {
        *(.rodata .rodata.calibration_pulse)
        *(.rodata.*)
        . = ALIGN(4);
    } > FLASH

    .ARM.exidx : { *(.ARM.exidx*) } > FLASH

    /* Reset copies executable code and initialized data in one pass. */
    .ramfunc :
    {
        _sdata = .;
        KEEP(*(.ramfunc))
        /* The 64-bit division, which every pass uses, see base/ram_code.h. */
        *libgcc.a:_aeabi_ldivmod.o(.text*)
        *libgcc.a:_udivmoddi4.o(.text*)
    } > RAM AT> FLASH :code
    _sidata = LOADADDR(.ramfunc);

    .data :
    {
        *(.data*)
        /* As .bss, which follows in the same segment without a gap. */
        . = ALIGN(8);
        _edata = .;
    } > RAM AT> FLASH :data

    .bss (NOLOAD) :
    {
        _sbss = .;
        *(.bss* COMMON)
        . = ALIGN(8);

        /* _sbrk has 888 bytes below the 2 KiB stack in the release image. */
        _heap_start = .;
        . += 888;
        _heap_end = .;
        . += 2K;
        _estack = .;

        /* Reset clears the profile buffers above the stack too. */
        *(.profiles)
        . = ALIGN(4);
        _ebss = .;
    } > RAM :data
}
