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
        *(.bss* COMMON)
        . = ALIGN(8);

        /* _sbrk has 888 bytes below the 2 KiB stack in the release image. */
        _heap_start = .;
        . += 888;
        _heap_end = .;
        . += 2K;
        _estack = .;

        /* Reset clears the profile and upload buffers above the stack too. */
        *(.profiles)
        *(.uploads)
        . = ALIGN(4);
        _ebss = .;
    } > RAM :data
}
