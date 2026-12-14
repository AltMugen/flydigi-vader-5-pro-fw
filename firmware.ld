/* B80 application. Only the RAM ABI is fixed. Flash contents follow the
   actual sizes of the objects, including shifts after edits to the C code. */
ENTRY(__start)
INCLUDE symbols.ld

SECTIONS
{
    .ram_code 0 :
    {
        *boot.o(.vectors)
        *analog.o(.ram_code)
        *clock.o(.ram_code)
        *flash.o(.ram_code)
        *gpio.o(.ram_code)
        *timer.o(.ram_code)
        *watchdog.o(.ram_code)
        *radio.o(.text.irq_handler)
        *stock.o(.text.ee_copy)
        *routes.o(.text.select_report)
        *more.o(.text.start_rx)
        *more.o(.text.power_tick)
        *more.o(.text.power_change)
        *radio.o(.text.radio_power)
        *more.o(.text.frame_sum)
        *link.o(.text.next_channel)
        *more.o(.text.verify_frame)
        *more.o(.text.radio_init)
        *radio.o(.text.send_frame)
        *radio.o(.text.dispatch)
        *radio.o(.text.tx_timer)
        *receive.o(.text.receive_payload)
        *radio.o(.text.radio_irq)
        *more.o(.text.accept_link)
        *more.o(.text.parse_response)
        *receive.o(.text.filter_axes)
        *hid_timer.o(.text.other_timer)
        *radio.o(.text.uart_reply)
        *stock.o(.text.byte_sum)
        *input.o(.text.parse_input)
        *input_path.o(.text.send_reply)
        *radio.o(.text.uart_irq)
        *more.o(.text.usb_ep1)
        *radio.o(.text.decay)
        *more.o(.text.make_xinput)
        *more.o(.text.extend_xinput)
        *stock.o(.text.stage_ef)
        *cache.o(.text.stage20)
        *cache.o(.text.stage7)
        *cache.o(.text.stage_ee)
        *otp_base.o(.ram_code)
        *otp_read.o(.ram_code)
        *pm.o(.ram_code)
        *wakeup.o(.text.cpu_wakeup_init)
        *pm_32k_rc.o(.ram_code)
        *rf_drv.o(.ram_code)
        *otp.o(.ram_code)
        . = ALIGN(256);
    }
    _ramcode_size_align_256_ = SIZEOF(.ram_code);
    _ramcode_size_div_256_ = SIZEOF(.ram_code) / 256;
    _ramcode_size_div_16_align_256_ = SIZEOF(.ram_code) / 16;
    _ictag_start_ = 0x840000 + SIZEOF(.ram_code);
    _ictag_end_ = _ictag_start_ + 256;
    ASSERT(_ictag_end_ <= 0x842b00, "RAM code overlaps retained data")

    .text :
    {
        *div_mod.o(.text)
        *string.o(.text.memcmp)
        *string.o(.text.bcopy)
        *string.o(.text.memset)
        *string.o(.text.memcpy)
        *adc.o(.text.adc_set_ref_voltage)
        *adc.o(.text.adc_set_ain_pre_scaler)
        *adc.o(.text.adc_init)
        *adc.o(.text.adc_set_gpio_calib_vref)
        *adc.o(.text.adc_set_vbat_calib_vref)
        *emi.o(.text.rf_set_power_level_index_singletone)
        *emi.o(.text.rf_set_channel_singletone)
        *more.o(.text.single_tone)
        *bsp.o(.text.sub_wr)
        *clock.o(.text.rc_24m_cal)
        *clock.o(.text.rc_32k_cal)
        *emi.o(.text.rf_emi_stop)
        *flash.o(.text.flash_read_data)
        *flash.o(.text.flash_page_program)
        *flash.o(.text.flash_erase_sector)
        *flash.o(.text.flash_read_mid)
        *flash.o(.text.flash_read_uid)
        *flash.o(.text.flash_read_mid_uid_with_check)
        *gpio.o(.text.gpio_set_func)
        *gpio.o(.text.gpio_set_input_en)
        *gpio.o(.text.gpio_setup_up_down_resistor)
        *timer.o(.text.timer0_set_mode)
        *timer.o(.text.timer_start)
        *uart.o(.text.IsPrime)
        *uart.o(.text.uart_init_baudrate)
        *uart.o(.text.uart_dma_enable)
        *uart.o(.text.uart_send_dma)
        *uart.o(.text.uart_recbuff_init)
        *uart.o(.text.uart_is_parity_error)
        *uart.o(.text.uart_clear_parity_error)
        *uart.o(.text.uart_set_pin_mux)
        *uart.o(.text.uart_gpio_set)
        *uart.o(.text.uart_mask_error_irq_enable)
        *usbhw.o(.text.usbhw_enable_manual_interrupt)
        *usbhw.o(.text.usbhw_read_ctrl_ep_u16)
        *more.o(.text.route_report)
        *radio.o(.text.store_callback)
        *control.o(.text.send_control_chunk)
        *control.o(.text.get_descriptor)
        *control.o(.text.get_hid_descriptor)
        *control.o(.text.set_hid)
        *control.o(.text.get_hid)
        *control.o(.text.control_request)
        *control.o(.text.usb_setup)
        *control.o(.text.usb_data)
        *control.o(.text.poll_usb)
        *link.o(.text.init_usb_irq)
        *link.o(.text.init_usb_fifo)
        *queue.o(.text.queue_reset)
        *queue.o(.text.queue_push)
        *queue.o(.text.queue_size)
        *queue.o(.text.queue_pop)
        *queue.o(.text.queue_front)
        *receive.o(.text.queue_command)
        *storage.o(.text.load_record)
        *entry.o(.text.fill_random)
        *storage.o(.text.load_settings)
        *entry.o(.text.main)
        *link.o(.text.begin_pairing)
        *link.o(.text.end_pairing)
        *service.o(.text.crc16)
        *storage.o(.text.reply_and_restart)
        *storage.o(.text.read_image_crc)
        *link.o(.text.reset_usb_queue)
        *update.o(.text.update_request)
        *service.o(.text.handle_vendor)
        *service.o(.text.usb_callback)
        *service.o(.text.flush_vendor)
        *service.o(.text.service_vendor)
        *more.o(.text.configure_timing_b0)
        *more.o(.text.configure_timing_a4)
        *link.o(.text.setup_usb)
        *link.o(.text.reset_channels)
        *link.o(.text.drop_link)
        *more.o(.text.rotate_channel)
        *more.o(.text.advance_handshake)
        *tx.o(.text.status_byte)
        *more.o(.text.link_ack)
        *service.o(.text.score_channels)
        *routes.o(.text.init_link)
        *service.o(.text.init_io)
        *input_path.o(.text.select_direct)
        *input_path.o(.text.update_path)
        *link.o(.text.retire)
        *tx.o(.text.stage_command)
        *tx.o(.text.prepare_frame)
        *tx.o(.text.service_tx)
        *more.o(.text.read_mode)
        *more.o(.text.set_test_mode)
        *cycle.o(.text.run_cycle)
        *storage.o(.text.append_record)
        *link.o(.text.save_unit)
        *link.o(.text.clear_unit)
        *input_path.o(.text.set_analog_flag)
        *host.o(.text.track_output)
        *host.o(.text.expire_output)
        *host.o(.text.output_active)
        *host.o(.text.configure_uart)
        *host.o(.text.remember_output)
        *host.o(.text.repeat_output)
        *desktop.o(.text.group_empty)
        *desktop.o(.text.desktop_empty)
        *desktop.o(.text.input_empty)
        *desktop.o(.text.group_equal)
        *desktop.o(.text.merge_desktop)
        *desktop.o(.text.clear_desktop)
        *cache.o(.text.clear_extra)
        *desktop.o(.text.stage_desktop)
        *desktop.o(.text.record_desktop)
        *descriptors.o(.text.get_os_string)
        *descriptors.o(.text.size_os_string)
        *descriptors.o(.text.get_qualifier)
        *descriptors.o(.text.size_qualifier)
        *descriptors.o(.text.get_os_header)
        *descriptors.o(.text.size_os_header)
        *descriptors.o(.text.get_os_compat)
        *descriptors.o(.text.size_os_compat)
        *descriptors.o(.text.get_xinput_caps)
        *descriptors.o(.text.size_xinput_caps)
        *descriptors.o(.text.get_xinput_zero)
        *descriptors.o(.text.size_xinput_zero)
        *descriptors.o(.text.get_device)
        *descriptors.o(.text.get_configuration)
        *descriptors.o(.text.size_configuration)
        *descriptors.o(.text.report_descriptor)
        *descriptors.o(.text.interface_descriptor)
        *descriptors.o(.text.get_language)
        *descriptors.o(.text.get_manufacturer)
        *descriptors.o(.text.size_manufacturer)
        *descriptors.o(.text.get_serial)
        *descriptors.o(.text.size_serial)
        *descriptors.o(.text.get_product)
        *descriptors.o(.text.size_product)
        *desktop.o(.text.send_other)
        *desktop.o(.text.send_vendor)
        *desktop.o(.text.send_desktop)
        *desktop.o(.text.send_keyboard)
        *desktop.o(.text.send_mouse)
        *desktop.o(.text.send_consumer)
        *desktop.o(.text.send_system)
        *desktop.o(.text.reset_queues)
        *receive.o(.text.report_changed)
        *host.o(.text.report_mode)
        *host.o(.text.report_version)
        *routes.o(.text.handle_output)
        *entry.o(.text.request_reboot)
        *more.o(.text.init_input_state)
        *more.o(.text.clear_pending)
        *stock.o(.text.has_ef)
        *stock.o(.text.clear_ef)
        *cache.o(.text.forward_ef)
        *calibration.o(.text.load_rf_cap)
        *calibration.o(.text.load_adc_trim)
        *calibration.o(.text.load_calibration)
        *radio.o(.text.crc32_half_cal)
        *checksum.o(.text.check_image_crc)
        *pm.o(.text.clock_time)
        *pm.o(.text.irq_disable)
        *pm.o(.text.pwm_kick_32k_pad.clone.1)
        *pm.o(.text.pm_set_suspend_power_cfg)
        *pm.o(.text.pwm_kick_32k_pad_times.clone.0)
        *pm.o(.text.cpu_wakeup_no_deepretn_back_init)
        *pm.o(.text.cpu_set_gpio_wakeup)
        *random.o(.text.adc_rng_result)
        *random.o(.text.rng_init)
        *random.o(.text.random_generator_init)
        *random.o(.text.rand)
        *rf_drv.o(.text.rf_mode_init)
        *rf_drv.o(.text.rf_set_pri_2M_mode)
        *rf_drv.o(.text.rf_set_channel)
        *rf_drv.o(.text.rf_set_power_level_index)
        *rf_drv.o(.text.rf_rx_buffer_set)
        *rf_drv.o(.text.rf_turn_off_internal_cap)
        *rf_drv.o(.text.rf_update_internal_cap)
    }

    .rodata :
    {
        . = ALIGN(4);
        *flash.o(.rodata.C.0.*)
        . = ALIGN(4);
        *data.o(.rodata.hopping)
        . = ALIGN(4);
        *data.o(.rodata.scan)
        . = ALIGN(4);
        *host.o(.rodata.track_output)
        . = ALIGN(4);
        *data.o(.rodata.axis_modes)
        . = ALIGN(4);
        *data.o(.rodata.masks)
        *data.o(.rodata.diff_masks)
        . = ALIGN(4);
        *usb.o(.rodata.xinput_zero)
        *usb.o(.rodata.xinput_caps)
        . = ALIGN(4);
        *usb.o(.rodata.configuration)
        . = ALIGN(4);
        *usb.o(.rodata.language)
        *usb.o(.rodata.os_string)
        . = ALIGN(4);
        *usb.o(.rodata.os_header)
        *usb.o(.rodata.private_hid)
        . = ALIGN(4);
        *usb.o(.rodata.qualifier)
        . = ALIGN(4);
        *usb.o(.rodata.desktop_hid)
        . = ALIGN(4);
        *usb.o(.rodata.vendor_hid)
        . = ALIGN(4);
        *usb.o(.rodata.os_compat)
        . = ALIGN(4);
        *calibration.o(.rodata.load_calibration)
        . = ALIGN(4);
        *data.o(.rodata.crc4)
        . = ALIGN(4);
        *rf_drv.o(.rodata.rf_chn_table)
        . = ALIGN(4);
    }

    _rstored_ = LOADADDR(.rodata) + SIZEOF(.rodata);
    .retention_data 0x842b00 : AT(_rstored_)
    {
        . = ALIGN(4);
        *adc.o(.retention_data)
        . = ALIGN(4);
        *clock.o(.retention_data)
        . = ALIGN(4);
        *flash.o(.retention_data)
        . = ALIGN(4);
        *pm.o(.retention_data)
        . = ALIGN(4);
        *random.o(.retention_data)
        . = ALIGN(4);
        *rf_drv.o(.retention_data)
        . = ALIGN(4);
    }
    _dstored_ = _rstored_ + SIZEOF(.retention_data);
    .data 0x842b5c : AT(_dstored_)
    {
        . = ALIGN(4);
        *flash.o(.data.flash_support_mid)
        . = ALIGN(4);
        *data.o(.data.defaults)
        . = ALIGN(4);
        *data.o(.data.scan_data)
        *data.o(.data.queue0)
        *data.o(.data.link_params)
        *data.o(.data.band_mode)
        . = ALIGN(4);
        *data.o(.data.rx_wait)
        *data.o(.data.channels)
        *data.o(.data.pairing)
        *data.o(.data.tx)
        *data.o(.data.last_ef)
        *data.o(.data.previous_mode)
        *data.o(.data.desktop_active)
        . = ALIGN(4);
        *data.o(.data.queue1)
        *data.o(.data.report_buffer)
        *data.o(.data.axis_mode)
        . = ALIGN(4);
        *usb.o(.rodata.manufacturer)
        *usb.o(.rodata.device)
        . = ALIGN(4);
        *usb.o(.rodata.product)
        *usb.o(.rodata.serial)
        . = ALIGN(4);
        *data.o(.data.enabled)
        . = ALIGN(4);
        *data.o(.data.reply_queue)
        *data.o(.data.command_queue)
        *data.o(.data.image_crc_state)
        . = ALIGN(4);
        *pm.o(.data.g_pm_r_delay_cycle)
        *pm.o(.data.g_pm_early_wakeup_time_us)
        . = ALIGN(4);
        *otp.o(.data.g_pce_timeout)
        . = ALIGN(4);
    }
    ASSERT(SIZEOF(.retention_data) == 0x5c, "Retention ABI changed")
    ASSERT(SIZEOF(.data) == 0x240, "Data ABI changed")

    .version (_dstored_ + SIZEOF(.data)) : AT(_dstored_ + SIZEOF(.data))
    {
        FILL(0xffffffff)
        *metadata.o(.rodata.version_strings)
        . = ALIGN(16);
    }
    _bin_size_ = LOADADDR(.version) + SIZEOF(.version) + 4;
    ASSERT(_bin_size_ <= 0x10000, "Image exceeds one slot")

    .irq_stack 0x842da0 (NOLOAD) : { *boot.o(.bss) }
    .bwpc 0x842f20 (NOLOAD) : { *uart.o(.bss.g_bwpc) }
    .uart_div 0x842f24 (NOLOAD) : { *uart.o(.bss.g_uart_div) }
    .ep_src 0x842f48 (NOLOAD) : { *control.o(.bss.ep_src) }
    .otp_program 0x843831 (NOLOAD) : { *pm.o(.bss.otp_program_flag) }
    .revision 0x843832 (NOLOAD) : { *pm.o(.bss.g_chip_version) }
    .rng 0x843834 (NOLOAD) : { *random.o(.bss.rng) }
    .irq_en 0x843838 (NOLOAD) : { *otp.o(.bss.g_irq_en) }

    /DISCARD/ : { *(*) }
}
