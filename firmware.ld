/* B80 flash boot, based on Telink boot.link. */
ENTRY(__start)

SECTIONS
{
    .ram_code 0 :
    {
        *(.vectors)
        *(EXCLUDE_FILE (*pm.o *pm_32k_rc.o *rf_drv.o *otp.o) .ram_code)
        *(.ram_code)
        . = ALIGN(256);
    }
    _ramcode_size_align_256_ = SIZEOF(.ram_code);
    _ramcode_size_div_256_ = SIZEOF(.ram_code) / 256;
    _ramcode_size_div_16_align_256_ = SIZEOF(.ram_code) / 16;
    _ictag_start_ = 0x840000 + SIZEOF(.ram_code);
    _ictag_end_ = _ictag_start_ + 256;

    .text :
    {
        *(.text)
        *string.o(.text.*)
        *adc.o(.text.*)
        *emi.o(.text.*_singletone)
        *tone.o(.text.*)
        *(EXCLUDE_FILE (*random.o *rf_drv.o) .text.*)
        *(.text.*)
    }

    .rodata :
    {
        *(.rodata .rodata.*)
    }

    . = ALIGN(4);
    _rstored_ = .;
    . = 0x840000 + 0x900 + _ramcode_size_align_256_;
    .retention_data : AT(_rstored_)
    {
        _retention_data_start_ = .;
        *(EXCLUDE_FILE (*random.o *rf_drv.o) .retention_data)
        *(.retention_data)
        . = ALIGN(4);
        _retention_data_end_ = .;
    }
    _dstored_ = _rstored_ + SIZEOF(.retention_data);
    .data : AT(_dstored_)
    {
        _start_data_ = .;
        *(.data .data.*)
        . = ALIGN(4);
        _end_data_ = .;
    }
    _start_bss_ = ALIGN(16);

    .sdk_version (_dstored_ + SIZEOF(.data)) : AT(_dstored_ + SIZEOF(.data))
    {
        FILL(0xffffffff)
        KEEP(*(.sdk_version))
        . = ALIGN(16);
    }
    /* tl_check_fw2 appends the 4-byte CRC after linking. */
    _bin_size_ = LOADADDR(.sdk_version) + SIZEOF(.sdk_version) + 4;
    ASSERT(_bin_size_ <= 0x10000, "Image exceeds one slot")

    .bss _start_bss_ (NOLOAD) :
    {
        *(.bss)
        *uart.o(.bss.*)
        *(.bss.usb)
        *control.o(.bss.*)
        *(.bss.state)
        *(.bss.pending7)
        *pm.o(.bss.*)
        *random.o(.bss.*)
        *otp.o(.bss.*)
        *adc.o(COMMON)
        *(.bss.buffers)
        *(.bss.*)
        *(COMMON)
        _end_bss_ = .;
    }
}
