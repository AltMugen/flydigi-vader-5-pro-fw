ENTRY(Reset_Handler)

/* Library and peripheral entry points linked by the factory build. */
EXTERN(__aeabi_fsub __aeabi_fmul __aeabi_fdiv __aeabi_fcmpgt __aeabi_f2iz __aeabi_f2uiz)
EXTERN(__aeabi_ldivmod __aeabi_uldivmod __popcountsi2)
EXTERN(printf puts snprintf vsnprintf memcmp memmove memset strncmp strncpy)
EXTERN(strcmp memcpy strlen)
EXTERN(easyflash_init ef_get_env_blob ef_del_env ef_set_env_blob)

EXTERN(ADC_DeInit ADC_Init ADC_Cmd ADC_DMACmd ADC_ResetCalibration ADC_GetResetCalibrationStatus)
EXTERN(ADC_StartCalibration ADC_GetCalibrationStatus ADC_SoftwareStartConvCmd)
EXTERN(ADC_RegularChannelConfig ADC_GetConversionValue ADC_GetFlagStatus ADC_ClearFlag DMA_DeInit)
EXTERN(DMA_Init DMA_Cmd DMA_ClearFlag DMA_GetITStatus DMA_ClearITPendingBit)
EXTERN(EXTI_ClearITPendingBit FLASH_SetLatency FLASH_Unlock FLASH_Lock FLASH_ErasePage)
EXTERN(FLASH_ProgramWord FLASH_ClearFlag FLASH_WaitForLastOperation GPIO_Init)
EXTERN(GPIO_ReadInputDataBit GPIO_SetBits GPIO_ResetBits GPIO_WriteBit GPIO_PinRemapConfig)
EXTERN(IWDG_WriteAccessCmd IWDG_SetPrescaler IWDG_SetReload IWDG_ReloadCounter IWDG_Enable)
EXTERN(PWR_BackupAccessCmd PWR_WakeUpPinCmd PWR_EnterSTANDBYMode PWR_GetFlagStatus PWR_ClearFlag)
EXTERN(RCC_DeInit RCC_HSEConfig RCC_HSICmd RCC_PLLCmd RCC_SYSCLKConfig RCC_HCLKConfig)
EXTERN(RCC_PCLK1Config RCC_PCLK2Config RCC_LSICmd RCC_AHBPeriphClockCmd RCC_APB2PeriphClockCmd)
EXTERN(RCC_APB1PeriphClockCmd RCC_APB2PeriphResetCmd RCC_GetFlagStatus RCC_ClearFlag SPI_Init)
EXTERN(SPI_Cmd SPI_I2S_SendData SPI_I2S_ReceiveData SPI_I2S_GetFlagStatus TIM_OC3Init)
EXTERN(TIM_TimeBaseStructInit TIM_Cmd TIM_CtrlPWMOutputs TIM_ITConfig TIM_ARRPreloadConfig)
EXTERN(TIM_OC1PreloadConfig TIM_OC3PreloadConfig TIM_CCxCmd TIM_ClearFlag TIM_ClearITPendingBit)
EXTERN(USART_Cmd USART_ITConfig USART_DMACmd USART_SendData USART_HalfDuplexCmd)
EXTERN(USART_GetFlagStatus USART_ClearFlag USART_GetITStatus NVIC_PriorityGroupConfig NVIC_Init)
EXTERN(SysTick_CLKSourceConfig)

_sidata = 0x080361e0;
_sdata = 0x20000000;
_edata = 0x200043a8;
_sbss = _edata;
_ebss = 0x2000d94c;
_heap_start = 0x20009db8;
_heap_end = 0x2000a130;
_estack = _heap_end + 2048;

PHDRS
{
    flash PT_LOAD FLAGS(5);
    ram_code PT_LOAD FLAGS(5);
    ram_data PT_LOAD FLAGS(6);
}

SECTIONS
{
    .vectors 0x08005000 : { KEEP(*(.isr_vector)) } :flash
    .startup 0x08010000 : {
        */startup/reset.o(.text*)
        KEEP(*/startup/syscalls.o(.text*))
    }
    .drivers : {
        */spl/stm32f10x_adc.o(.text*)
        */spl/stm32f10x_dma.o(.text*)
        */spl/stm32f10x_exti.o(.text*)
        */spl/stm32f10x_flash.o(.text*)
        */spl/stm32f10x_gpio.o(.text*)
        */spl/stm32f10x_iwdg.o(.text*)
        */spl/stm32f10x_pwr.o(.text*)
        */spl/stm32f10x_rcc.o(.text.RCC_DeInit .text.RCC_HSEConfig .text.RCC_HSICmd
                              .text.RCC_PLLCmd .text.RCC_SYSCLKConfig .text.RCC_HCLKConfig
                              .text.RCC_PCLK1Config .text.RCC_PCLK2Config)
        KEEP(*/driver/clock.o(.text.usb_clock_config .text.adc_clock_config))
        */spl/stm32f10x_rcc.o(.text.RCC_LSICmd)
        KEEP(*/driver/clock.o(.text.clock_frequencies))
        */spl/stm32f10x_rcc.o(.text*)
        */spl/stm32f10x_spi.o(.text*)
        KEEP(*/driver/timer.o(.text*))
        */spl/stm32f10x_tim.o(.text*)
        KEEP(*/driver/aux.o(.text*))
        KEEP(*/driver/uart.o(.text*))
        */spl/stm32f10x_usart.o(.text*)
        */spl/misc.o(.text*)
        */driver/system.o(.text*)
        KEEP(*/driver/delay.o(.text*))
    }
    .main : { *main.o(.text*) }
    .boot 0x080115d0 : {
        KEEP(*/system/boot.o(.text*))
        KEEP(*/system/scheduler.o(.text*))
    }
    .states 0x08011b10 : {
        KEEP(*/system/state.o(.text*))
        KEEP(*/system/status.o(.text*))
        KEEP(*/system/actions.o(.text*))
        KEEP(*/system/transitions.o(.text*))
        KEEP(*/system/select.o(.text*))
    }
    .mapping_patch 0x08012108 : { KEEP(*/mapping/patch.o(.text*)) }
    .timebase 0x08012170 : { KEEP(*/system/timebase.o(.text*)) }
    .board 0x08012240 : {
        KEEP(*/system/board.o(.text*))
        KEEP(*/system/hardware.o(.text*))
        KEEP(*/system/peripherals.o(.text.board_*))
        KEEP(*/system/spi.o(.text*))
    }
    .timers 0x0801263c : { KEEP(*/system/timers.o(.text*)) }
    .serial 0x080126bc : { KEEP(*/system/serial.o(.text*)) }
    .interrupts 0x080126f8 : { KEEP(*/startup/interrupts.o(.text*)) }
    .analog 0x08012810 : {
        KEEP(*/driver/adc.o(.text*))
        KEEP(*/driver/pins.o(.text*))
    }
    .pins 0x08012d10 : { KEEP(*/system/pins.o(.text*)) }
    .pulse_width 0x08012d38 : { KEEP(*/driver/pwm.o(.text*)) }
    .intervals 0x08013044 : { KEEP(*/driver/interval.o(.text*)) }
    .usart 0x080132fc : {
        KEEP(*/driver/half_duplex.o(.text*))
        KEEP(*/driver/serial.o(.text*))
    }
    .spi 0x08013780 : { KEEP(*/driver/spi.o(.text*)) }
    .monitor_start 0x08013b38 : { KEEP(*/driver/monitor.o(.text*)) }
    .sensor 0x08013da8 : { KEEP(*/driver/imu.o(.text*)) }
    .motor_outputs 0x08014518 : {
        KEEP(*/system/peripherals.o(.text.drive_grips))
        KEEP(*/driver/motors.o(.text*))
    }
    .easyflash 0x0801472c : {
        *easyflash.o(.text*)
        *ef_env.o(.text*)
        */storage/region.o(.text*)
        */storage/port.o(.text*)
        *ef_utils.o(.text*)
    }
    .usb_standard 0x08015f18 : { KEEP(*/usb/standard.o(.text*)) }
    .usb_control 0x080162a4 : { KEEP(*/usb/control.o(.text*)) }
    .usb_transfer 0x080168a4 : { KEEP(*/usb/transfer.o(.text*)) }
    .usb_io 0x08016a7c : { KEEP(*/usb/io.o(.text*)) }
    .usb_hardware 0x08016cb4 : { KEEP(*/usb/hardware.o(.text*)) }
    .usb_hid 0x08016e94 : {
        KEEP(*/usb/hid.o(.text*))
        KEEP(*/usb/reports.o(.text*))
    }
    .usb_power 0x080170a4 : { KEEP(*/usb/power.o(.text*)) }
    .usb_image 0x0801725c : { KEEP(*/usb/image.o(.text*)) }
    .usb_features 0x080173d0 : { KEEP(*/usb/features.o(.text*)) }
    .input_debounce 0x080174f4 : { KEEP(*/input/debounce.o(.text*)) }
    .input_setup 0x08017550 : { KEEP(*/input/process.o(.text*)) }
    .input_gauge 0x080177e0 : { KEEP(*/input/gauge.o(.text*)) }
    .input_filter_init 0x080178e4 : { KEEP(*/input/filter.o(.text.axis_filter_init)) }
    .input_scan 0x080178f8 : {
        KEEP(*/input/motion.o(.text*))
        KEEP(*/input/controls.o(.text*))
    }
    .calibration 0x08017b2c : {
        KEEP(*/input/calibration.o(.text*))
        KEEP(*/input/gyro.o(.text*))
        KEEP(*/input/stick.o(.text*))
        KEEP(*/input/rebound.o(.text*))
        KEEP(*/input/triggers.o(.text*))
    }
    .mapping 0x08018614 : {
        KEEP(*/mapping/handler.o(.text*))
        KEEP(*/mapping/requests.o(.text*))
        KEEP(*/mapping/frame.o(.text*))
    }
    .shortcuts 0x08018904 : {
        KEEP(*/input/home.o(.text*))
        KEEP(*/input/turbo.o(.text*))
        KEEP(*/input/actions.o(.text*))
        KEEP(*/input/combo.o(.text*))
    }
    .local_remap 0x08018f94 : { KEEP(*/input/remap.o(.text*)) }
    .shortcut_modes 0x08019658 : { KEEP(*/input/mode.o(.text*)) }
    .haptic_channels 0x080196a0 : {
        KEEP(*/haptics/channels.o(.text*))
        KEEP(*/haptics/defaults.o(.text*))
    }
    .haptic_init 0x08019ab4 : { KEEP(*/haptics/engine.o(.text.haptics_init .text.override_effect)) }
    .haptic_feedback 0x08019d64 : { KEEP(*/haptics/engine.o(.text.haptic_overrides .text.trigger_mode .text.grip_mode .text.trigger_threshold .text.test_grips .text.has_grip_stream .text.reset_stream_inputs .text.test_stream_gains .text.stop_test_motors .text.cancel_pulse .text.start_pulse .text.start_long_pulse .text.start_short_pulse .text.haptics_update)) }
    .feedback_lock 0x0801a228 : { KEEP(*/haptics/engine.o(.text.pulse_locked .text.reload_effects)) }
    .pulse 0x0801a2bc : { KEEP(*/haptics/pulse.o(.text*)) }
    .motor_commands 0x0801a394 : { KEEP(*/haptics/commands.o(.text*)) }
    .motor_stats 0x0801a5b8 : { KEEP(*/haptics/stats.o(.text*)) }
    .motor_stream 0x0801a818 : { KEEP(*/haptics/stream.o(.text*)) }
    .bands 0x0801acf0 : { KEEP(*/haptics/bands.o(.text.reset_bands .text.bands_init .text.lookup_band)) }
    .oscillators 0x0801aef8 : {
        KEEP(*/haptics/bands.o(.text.render_band))
        KEEP(*/haptics/waveform.o(.text*))
        KEEP(*/haptics/rumble.o(.text*))
    }
    .duty 0x0801b418 : {
        KEEP(*/haptics/duty.o(.text*))
        KEEP(*/haptics/playback.o(.text.update_edges .text.next_sample))
    }
    .playback 0x0801b5bc : {
        KEEP(*/haptics/playback.o(.text*))
        KEEP(*/haptics/selection.o(.text*))
    }
    .motors 0x0801ba4c : { KEEP(*/haptics/motor.o(.text*)) }
    .trigger_control 0x0801ba74 : {
        KEEP(*/haptics/triggers.o(.text*))
        KEEP(*/haptics/grips.o(.text*))
    }
    .tone 0x0801c6cc : { KEEP(*/haptics/tone.o(.text*)) }
    .controller 0x0801c950 : { KEEP(*/protocol/controller.o(.text*)) }
    .protocol_signals 0x0801cd98 : { KEEP(*/protocol/signals.o(.text*)) }
    .transfers 0x0801cebc : {
        KEEP(*/protocol/blob.o(.text*))
        KEEP(*/protocol/transfer.o(.text*))
    }
    .shortcut_reports 0x0801d1a0 : {
        KEEP(*/protocol/keyboard.o(.text*))
        KEEP(*/protocol/routes.o(.text*))
    }
    .post_frame 0x0801d36c : { KEEP(*/protocol/legacy.o(.text.post_frame)) }
    .link 0x0801d38c : { KEEP(*/protocol/link.o(.text*)) }
    .transport 0x0801d4bc : { KEEP(*/protocol/transport.o(.text*)) }
    .reset_queues 0x0801d790 : { KEEP(*/protocol/buffers.o(.text*)) }
    .companion 0x0801d7ac : { KEEP(*/protocol/companion.o(.text*)) }
    .input_reports 0x0801d99c : { KEEP(*/protocol/reports.o(.text*)) }
    .protocol 0x0801dd64 : {
        KEEP(*/protocol/init.o(.text*))
        KEEP(*/protocol/frame.o(.text*))
        KEEP(*/protocol/dispatch.o(.text*))
    }
    .device_commands 0x0801def8 : { KEEP(*/protocol/device.o(.text*)) }
    .profile_ack 0x0801e144 : { KEEP(*/protocol/profile_write.o(.text.profile_ack)) }
    .profile_protocol 0x0801e1c0 : {
        KEEP(*/protocol/profiles.o(.text.profile_reset .text.profile_save .text.profile_checksums))
        KEEP(*/protocol/profiles.o(.text.profile_reply .text.profile_list))
        KEEP(*/protocol/profiles.o(.text.profile_select))
    }
    .profile_transfer 0x0801e410 : { KEEP(*/protocol/profile_write.o(.text*)) }
    .profile_read 0x0801e8d8 : { KEEP(*/protocol/profile_read.o(.text*)) }
    .profile_commands 0x0801eb80 : { KEEP(*/protocol/profiles.o(.text*)) }
    .output_commands 0x0801ec04 : { KEEP(*/protocol/output.o(.text*)) }
    .power_commands 0x0801f0a4 : { KEEP(*/protocol/power.o(.text*)) }
    .factory_commands 0x0801f164 : { KEEP(*/protocol/factory.o(.text*)) }
    .settings_commands 0x0801f41c : { KEEP(*/protocol/settings.o(.text*)) }
    .notices 0x0801f5f0 : { KEEP(*/protocol/notices.o(.text*)) }
    .key_events 0x0801f6d4 : { KEEP(*/protocol/key_events.o(.text*)) }
    .injection 0x0801f924 : { KEEP(*/protocol/injection.o(.text*)) }
    .reports 0x0801ffd0 : {
        KEEP(*/protocol/keyboard_state.o(.text*))
        KEEP(*/protocol/readings.o(.text*))
    }
    .snapshot 0x08020730 : { KEEP(*/protocol/snapshot.o(.text*)) }
    .append_trace 0x0802092c : { KEEP(*/protocol/log.o(.text.append_trace)) }
    .legacy_update 0x080209a0 : { KEEP(*/protocol/legacy_reports.o(.text.update_legacy_reports)) }
    .logging 0x08020b2c : {
        KEEP(*/protocol/log.o(.text.trace_init .text.trace_log .text.trace_output))
        KEEP(*/protocol/diagnostics.o(.text.legacy_frame))
        KEEP(*/protocol/legacy.o(.text.save_inputs))
    }
    .legacy_commands 0x08020c1c : { KEEP(*/protocol/diagnostics.o(.text*)) }
    .read_trace 0x08021158 : { KEEP(*/protocol/log.o(.text*)) }
    .stream 0x080211b8 : { KEEP(*/protocol/events.o(.text*)) }
    .legacy_access 0x080213d0 : {
        KEEP(*/protocol/legacy.o(.text*))
        KEEP(*/protocol/legacy_reports.o(.text*))
    }
    .load_calibration 0x0802144c : { KEEP(*/storage/state.o(.text.load_calibration)) }
    .schedule_write 0x080214bc : { KEEP(*/storage/changes.o(.text.schedule_write)) }
    .current_state 0x08021598 : {
        KEEP(*/storage/state.o(.text.read_current))
        KEEP(*/storage/current.o(.text.read_default))
    }
    .dispatch_blob 0x08021788 : { KEEP(*/storage/state.o(.text.dispatch_blob)) }
    .enqueue_change 0x08021808 : { KEEP(*/storage/queue.o(.text*)) }
    .load_settings 0x08021854 : { KEEP(*/storage/load.o(.text*)) }
    .change_requests 0x080219c8 : { KEEP(*/storage/changes.o(.text.request_slot .text.request_reset)) }
    .device_state 0x08021a24 : {
        KEEP(*/storage/current.o(.text*))
        KEEP(*/storage/state.o(.text.set_* .text.link_state .text.settings .text.device_* .text.request_model .text.model_* .text.haptic_profile .text.*_record .text.publish_gyro))
    }
    .record_update 0x08021c48 : { KEEP(*/storage/update.o(.text.update_record)) }
    .trigger_type 0x08021e78 : { KEEP(*/storage/changes.o(.text.set_trigger_type)) }
    .reset_profiles 0x08021ebc : { KEEP(*/storage/update.o(.text.reset_config)) }
    .flush_config 0x080220b8 : { KEEP(*/storage/changes.o(.text.flush_changes)) }
    .device_update 0x08022108 : { KEEP(*/storage/device_update.o(.text*)) }
    .snapshots 0x080228b0 : { KEEP(*/storage/update.o(.text*)) }
    .read_settings 0x08022948 : { KEEP(*/storage/state.o(.text.read_settings)) }
    .config_requests 0x08022d24 : { KEEP(*/storage/changes.o(.text.request_save .text.request_config_reset .text.settings_busy .text.request_edit .text.request_pairing .text.request_mode .text.queue_mode_switch .text.process_config_requests)) }
    .lighting_cache 0x08022e9c : { KEEP(*/storage/lighting.o(.text*)) }
    .sleep_flags 0x08022fac : { KEEP(*/storage/sleep.o(.text*)) }
    .storage_keys 0x0802312c : { KEEP(*/storage/keys.o(.text*)) }
    .cache 0x08023140 : { KEEP(*/storage/cache.o(.text*)) }
    .mapping_conversion 0x08023528 : { KEEP(*/storage/convert.o(.text*)) }
    .default_records 0x080239e0 : { KEEP(*/storage/records.o(.text.copy_default .text.reset_record)) }
    .blobs 0x08023b14 : { KEEP(*/storage/blobs.o(.text*)) }
    .stored_records 0x08023b88 : { KEEP(*/storage/records.o(.text*)) }
    .presets 0x08023d1c : {
        KEEP(*/storage/profile.o(.text*))
        KEEP(*/lighting/presets.o(.text*))
    }
    .mode_select 0x08023db8 : { KEEP(*/protocol/mode_select.o(.text*)) }
    .event_log 0x08023e04 : { KEEP(*/system/events.o(.text*)) }
    .reserved_reports 0x08023e08 : {
        KEEP(*/protocol/reserved.o(.text*))
        KEEP(*/protocol/test_mode.o(.text*))
        KEEP(*/protocol/wake.o(.text*))
    }
    .mode_control 0x08023eac : { KEEP(*/protocol/mode_control.o(.text*)) }
    .indications 0x08024288 : { KEEP(*/lighting/indication.o(.text*)) }
    .decode_lighting 0x080248b8 : { KEEP(*/lighting/palette.o(.text*)) }
    .dock 0x08024db4 : {
        KEEP(*/protocol/feedback.o(.text*))
        KEEP(*/protocol/dock_serial.o(.text*))
        KEEP(*/protocol/dock.o(.text*))
        KEEP(*/protocol/dock_commands.o(.text*))
    }
    .pairing 0x08025350 : { KEEP(*/system/pairing.o(.text*)) }
    .factory 0x08025508 : { KEEP(*/system/factory.o(.text*)) }
    .motor_tests 0x080257d8 : { KEEP(*/haptics/test.o(.text*)) }
    .companion_reports 0x08025d08 : { KEEP(*/protocol/board_report.o(.text*)) }
    .display 0x08026010 : {
        KEEP(*/lighting/display.o(.text.handle_pairing_code .text.save_board_version .text.board_indicator))
        KEEP(*/lighting/display.o(.text.update_display))
        KEEP(*/lighting/display.o(.text*))
    }
    .board_protocol 0x08026bd8 : { KEEP(*/protocol/board.o(.text*)) }
    .power_sequence 0x080270ec : { KEEP(*/system/sequence.o(.text*)) }
    .mode_handlers 0x080272e0 : {
        KEEP(*/system/power_poll.o(.text.enter_suspend .text.select_low_power .text.select_wake .text.select_off))
        KEEP(*/system/power_poll.o(.text*))
    }
    .mode_state 0x08027540 : { KEEP(*/system/power_modes.o(.text*)) }
    .controller_power 0x080275a4 : {
        KEEP(*/system/power.o(.text.stop_controller))
        KEEP(*/system/power_state.o(.text*))
    }
    .power_requests 0x080279cc : {
        KEEP(*/system/requests.o(.text*))
        KEEP(*/system/power.o(.text*))
    }
    .companion_power 0x08027b78 : { KEEP(*/system/companion_power.o(.text*)) }
    .sleep 0x08027d5c : {
        KEEP(*/system/sleep.o(.text*))
        KEEP(*/system/wake.o(.text*))
        KEEP(*/system/sleep_policy.o(.text*))
    }
    .engine_version 0x08028200 : { KEEP(*/mapping/version.o(.text*)) }
    .mapping_engine 0x08028208 : {
        KEEP(*/mapping/engine.o(.text*))
        KEEP(*/mapping/output.o(.text*))
    }
    .mapping_stages 0x0802889c : {
        KEEP(*/mapping/profiling.o(.text*))
        KEEP(*/mapping/stages.o(.text*))
    }
    .mapping_header 0x08028c08 : { KEEP(*/mapping/config.o(.text.index_modifiers .text.check_config .text.index_triggers)) }
    .layer_init 0x08028db0 : { KEEP(*/mapping/config.o(.text.index_layer .text.clear_layer)) }
    .layer_rebuild 0x08028f60 : { KEEP(*/mapping/rebuild.o(.text*)) }
    .mapping_config_load 0x08029860 : { KEEP(*/mapping/config.o(.text.load_mapping .text.select_layer)) }
    .xmul_zones 0x08029cac : { KEEP(*/mapping/edit.o(.text.skip_zones)) }
    .xmul_edit 0x08029d58 : { KEEP(*/mapping/edit.o(.text.edit_binding)) }
    .xmul_curves 0x0802a100 : { KEEP(*/mapping/edit.o(.text.find_curves .text.edit_curves)) }
    .xmul 0x0802a398 : { KEEP(*/mapping/xmul.o(.text*)) }
    .mapping_keys 0x0802a680 : {
        KEEP(*/mapping/buttons.o(.text.button_down .text.button_mask .text.runtime_init))
        KEEP(*/mapping/runtime.o(.text*))
        KEEP(*/mapping/buttons.o(.text*))
    }
    .mapping_events 0x0802aa38 : { KEEP(*/mapping/events.o(.text*)) }
    .held_buttons 0x0802aca8 : {
        KEEP(*/mapping/holds.o(.text*))
        KEEP(*/mapping/actions.o(.text*))
    }
    .macro_actions 0x0802b0f8 : {
        KEEP(*/mapping/activation.o(.text*))
        KEEP(*/mapping/result.o(.text*))
    }
    .mapping_bindings 0x0802b314 : { KEEP(*/mapping/bindings.o(.text*)) }
    .macros 0x0802b748 : {
        KEEP(*/mapping/macros.o(.text*))
        KEEP(*/mapping/turbo.o(.text*))
        KEEP(*/mapping/turbo_owners.o(.text*))
    }
    .layer_switch 0x0802be58 : { KEEP(*/mapping/layers.o(.text*)) }
    .action_validation 0x0802c04c : {
        KEEP(*/mapping/validate.o(.text.validate_action))
        KEEP(*/mapping/motion_curve.o(.text*))
        KEEP(*/mapping/validate.o(.text*))
    }
    .motion_mapping 0x0802c560 : { KEEP(*/mapping/motion.o(.text*)) }
    .zone_actions 0x0802cb4c : { KEEP(*/mapping/zone_actions.o(.text*)) }
    .analog_zones 0x0802cfe8 : { KEEP(*/mapping/zones.o(.text*)) }
    .zone_geometry 0x0802d104 : { KEEP(*/mapping/geometry.o(.text*)) }
    .curve_engine 0x0802d2d8 : {
        KEEP(*/mapping/curves.o(.text*))
        KEEP(*/mapping/curve_state.o(.text*))
        KEEP(*/mapping/curve.o(.text*))
        KEEP(*/mapping/curve_profile.o(.text*))
    }
    .curve_defaults 0x0802e144 : { KEEP(*/mapping/defaults.o(.text*)) }
    .pll 0x0802e330 : { KEEP(*/driver/pll.o(.text*)) }
    .runtime 0x0802e42c : {
        *libgcc.a:*(.text*)
        *libc_nano.a:*(.text*)
    }
    .to_ram 0x080301e8 : { KEEP(*/startup/bridges.o(.to_ram)) }
    .rodata 0x08030240 : {
        KEEP(*/system/pins.o(.rodata*))
        KEEP(*/input/calibration.o(.rodata*))
        KEEP(*/input/actions.o(.rodata))
        KEEP(*/input/remap.o(.rodata))
        KEEP(*/storage/device_update.o(.rodata))
        KEEP(*/system/sleep.o(.rodata))
        KEEP(*/mapping/output.o(.rodata))
        KEEP(*/mapping/curve_profile.o(.rodata*))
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
        KEEP(*/mapping/handler.o(.rodata.mapping_reload*))
        KEEP(*/input/home.o(.rodata*))
        KEEP(*/mapping/handler.o(.rodata*))
        KEEP(*/mapping/patch.o(.rodata*))
        KEEP(*/input/combo_messages.o(.rodata*))
        KEEP(*/input/shortcuts.o(.rodata*))
        KEEP(*/input/remap.o(.rodata*))
        KEEP(*/haptics/defaults.o(.rodata*))
        KEEP(*/haptics/bands.o(.rodata*))
        KEEP(*/haptics/waveform.o(.rodata*))
        KEEP(*/haptics/effects.o(.rodata*))
        KEEP(*/haptics/selection.o(.rodata*))
        KEEP(*/haptics/levels.o(.rodata*))
        KEEP(*/protocol/transfer_messages.o(.rodata*))
        KEEP(*/protocol/keyboard.o(.rodata*))
        KEEP(*/protocol/identity.o(.rodata*))
        KEEP(*/protocol/device_messages.o(.rodata.log_version_warning .rodata.log_reset_post .rodata.log_slot_save .rodata.log_switch* .rodata.log_full_transfer .rodata.log_delta_transfer))
        KEEP(*/protocol/output.o(.rodata*))
        KEEP(*/protocol/factory.o(.rodata*))
        KEEP(*/protocol/device_messages.o(.rodata*))
        KEEP(*/input/buttons.o(.rodata*))
        KEEP(*/protocol/injection.o(.rodata*))
        KEEP(*/protocol/snapshot.o(.rodata*))
        KEEP(*/protocol/diagnostics.o(.rodata*))
        KEEP(*/storage/profile_messages.o(.rodata.stick_key .rodata.factory_stick_key .rodata.imu_key .rodata.trace_blob_dispatch .rodata.device_id_key))
        KEEP(*/storage/device_update.o(.rodata*))
        KEEP(*/storage/profile_messages.o(.rodata*))
        KEEP(*/storage/changes.o(.rodata*))
        KEEP(*/protocol/log.o(.rodata*))
        KEEP(*/storage/fallback.o(.rodata*))
        KEEP(*/storage/keys.o(.rodata*))
        KEEP(*/storage/defaults.o(.rodata*))
        KEEP(*/storage/profile.o(.rodata*))
        KEEP(*/lighting/presets.o(.rodata*))
        KEEP(*/protocol/mode_messages.o(.rodata*))
        KEEP(*/protocol/modes.o(.rodata*))
        */lighting/palette.o(.rodata*)
        KEEP(*/system/pairing.o(.rodata*))
        KEEP(*/haptics/test.o(.rodata*))
        KEEP(*/lighting/animation.o(.rodata*))
        KEEP(*/system/sequence.o(.rodata*))
        KEEP(*/system/power_modes.o(.rodata*))
        KEEP(*/mapping/version.o(.rodata*))
        KEEP(*/mapping/errors.o(.rodata.error_config_short))
        KEEP(*/mapping/config.o(.rodata*))
        KEEP(*/mapping/errors.o(.rodata*))
        KEEP(*/mapping/sectors.o(.rodata*))
        *(.rodata*)
        . = ALIGN(4);
    }
    .ARM.exidx : { *(.ARM.exidx*) }
    .clock_start 0x20000000 : AT(_sidata + 0x0) { KEEP(*/driver/clock_init.o(.text*)) } :ram_code
    .input_filter 0x20000090 : AT(_sidata + 0x90) { KEEP(*/input/filter.o(.text.ram_filter_axes)) }
    .process_calibration 0x200001c0 : AT(_sidata + 0x1c0) { KEEP(*/input/calibration_update.o(.text*)) }
    .gyro_filter 0x20000a8c : AT(_sidata + 0xa8c) { KEEP(*/input/gyro_filter.o(.text*)) }
    .stick_filter 0x20000eac : AT(_sidata + 0xeac) { KEEP(*/input/stick_filter.o(.text*)) }
    .stick_radius 0x200012c0 : AT(_sidata + 0x12c0) { KEEP(*/input/radius.o(.text*)) }
    .rebound_filter 0x20001560 : AT(_sidata + 0x1560) { KEEP(*/input/rebound_filter.o(.text*)) }
    .trigger_compensation 0x20001fe8 : AT(_sidata + 0x1fe8) { KEEP(*/input/compensation.o(.text*)) }
    .queue 0x200021dc : AT(_sidata + 0x21dc) { KEEP(*/protocol/queue.o(.text*)) }
    .merge_actions 0x20002260 : AT(_sidata + 0x2260) { KEEP(*/mapping/merge.o(.text*)) }
    .transform 0x200025e8 : AT(_sidata + 0x25e8) { KEEP(*/mapping/transform.o(.text*)) }
    .curve_evaluation 0x20002db8 : AT(_sidata + 0x2db8) { KEEP(*/mapping/interpolate.o(.text*)) }
    .to_flash 0x20002ff0 : AT(_sidata + 0x2ff0) { KEEP(*/startup/bridges.o(.to_flash)) }
    .prescalers 0x200031a8 : AT(_sidata + 0x31a8) { */driver/clock.o(.data*) } :ram_data
    .state_data 0x200031c8 : AT(_sidata + 0x31c8) { KEEP(*/system/state.o(.data*)) }
    .timer_map 0x200031cc : AT(_sidata + 0x31cc) { KEEP(*/system/timers.o(.data*)) }
    .backup 0x200031e4 : AT(_sidata + 0x31e4) { */storage/region.o(.data*) }
    .usb_serial 0x200031e8 : AT(_sidata + 0x31e8) { KEEP(*/usb/hardware.o(.data*)) }
    .usb_handlers 0x20003204 : AT(_sidata + 0x3204) { KEEP(*/usb/transfer.o(.data*)) }
    .usb_descriptors 0x2000323c : AT(_sidata + 0x323c) { KEEP(*/usb/descriptors.o(.data*)) }
    .usb_suspend_mode 0x200032d2 : AT(_sidata + 0x32d2) { KEEP(*/usb/power.o(.data*)) }
    .usb_features_table 0x200032d4 : AT(_sidata + 0x32d4) { KEEP(*/usb/features.o(.data*)) }
    .remap_defaults 0x200032f4 : AT(_sidata + 0x32f4) { KEEP(*/input/remap.o(.data*)) }
    .stream_defaults 0x200032f9 : AT(_sidata + 0x32f9) { KEEP(*/haptics/stream.o(.data*)) }
    .transfer_id 0x20003303 : AT(_sidata + 0x3303) { KEEP(*/protocol/transfer.o(.data*)) }
    .packet_queues 0x20003304 : AT(_sidata + 0x3304) { KEEP(*/protocol/buffers.o(.data*)) }
    .transfer_kind 0x20003328 : AT(_sidata + 0x3328) { KEEP(*/protocol/profile_write.o(.data*)) }
    .cached_kind 0x20003329 : AT(_sidata + 0x3329) { KEEP(*/protocol/profile_read.o(.data*)) }
    .rumble_first 0x2000332a : AT(_sidata + 0x332a) { KEEP(*/protocol/output.o(.data*)) }
    .mapping_cache 0x2000332c : AT(_sidata + 0x332c) { KEEP(*/storage/cache.o(.data*)) }
    .sweep_gain 0x2000433c : AT(_sidata + 0x433c) { KEEP(*/haptics/test.o(.data*)) }
    .display_defaults 0x2000433d : AT(_sidata + 0x433d) { KEEP(*/lighting/display.o(.data*)) }
    .companion_defaults 0x20004340 : AT(_sidata + 0x4340) { KEEP(*/system/companion_power.o(.data*)) }
    .media_key 0x20004348 : AT(_sidata + 0x4348) { KEEP(*/mapping/output.o(.data*)) }
    .data 0x2000434c : AT(0x0803a52c) { *(.data*) }
    .heap_ptr _sbss (NOLOAD) : { */startup/syscalls.o(.bss*) }
    .ticks (NOLOAD) : { */driver/delay.o(.bss*) }
    .startup_state 0x200043b8 (NOLOAD) : {
        KEEP(*/system/boot.o(.bss*))
        KEEP(*/system/scheduler.o(.bss*))
    }
    .state_ram 0x20004467 (NOLOAD) : {
        KEEP(*/system/state.o(.bss*))
        KEEP(*/system/status.o(.bss*))
    }
    .timebase_ram 0x20004474 (NOLOAD) : { KEEP(*/system/timebase.o(.bss*)) }
    .fault_frame 0x20004480 (NOLOAD) : { KEEP(*/startup/interrupts.o(.bss*)) }
    .input_pins 0x200044a0 (NOLOAD) : {
        KEEP(*/driver/adc.o(.bss*))
        KEEP(*/driver/pins.o(.bss*))
    }
    .tone_buffers 0x20004524 (NOLOAD) : { KEEP(*/haptics/tone.o(.bss.right_buffer .bss.left_buffer)) }
    .pwm_ram 0x200047a4 (NOLOAD) : { KEEP(*/driver/pwm.o(.bss*)) }
    .timer_callbacks 0x200047b8 (NOLOAD) : { KEEP(*/driver/interval.o(.bss*)) }
    .serial_ram 0x200047cc (NOLOAD) : {
        KEEP(*/driver/half_duplex.o(.bss*))
        KEEP(*/driver/serial.o(.bss*))
    }
    .spi_callback 0x20004964 (NOLOAD) : { KEEP(*/driver/spi.o(.bss*)) }
    .monitor_ram 0x20004968 (NOLOAD) : { KEEP(*/driver/monitor.o(.bss*)) }
    .sensor_ram 0x20004a88 (NOLOAD) : { KEEP(*/driver/imu.o(.bss*)) }
    .motor_ram 0x20004aa4 (NOLOAD) : { KEEP(*/driver/motors.o(.bss*)) }
    .storage 0x20004ab4 (NOLOAD) : {
        *easyflash.o(.bss*)
        *ef_env.o(.bss*)
    }
    .usb_control_state 0x20004bbc (NOLOAD) : { KEEP(*/usb/standard.o(.bss*)) }
    .usb_context 0x20004bc4 (NOLOAD) : {
        KEEP(*/usb/control.o(.bss*))
        KEEP(*/usb/transfer.o(.bss*))
        KEEP(*/usb/hardware.o(.bss*))
    }
    .hid_buffers 0x20004bfa (NOLOAD) : { KEEP(*/usb/reports.o(.bss*)) }
    .usb_resume_state 0x20004c7c (NOLOAD) : { KEEP(*/usb/power.o(.bss*)) }
    .hid_state 0x20004ca4 (NOLOAD) : {
        KEEP(*/usb/hid.o(.bss*))
        KEEP(*/usb/features.o(.bss*))
    }
    .input_filters 0x20004cb0 (NOLOAD) : {
        KEEP(*/input/process.o(.bss*))
        KEEP(*/input/gauge.o(.bss*))
    }
    .input_scan_ram 0x20004cf8 (NOLOAD) : { KEEP(*/input/controls.o(.bss*)) }
    .calibration_records 0x20004d1c (NOLOAD) : { KEEP(*/input/calibration.o(.bss.gyro_data .bss.stick_data)) }
    .learned_bias 0x20004d68 (NOLOAD) : { KEEP(*/input/calibration_update.o(.bss*)) }
    .calibration_ram 0x20004d78 (NOLOAD) : { KEEP(*/input/calibration.o(.bss*)) }
    .mapping_ram 0x20005044 (NOLOAD) : {
        KEEP(*/mapping/handler.o(.bss*))
        KEEP(*/mapping/requests.o(.bss*))
    }
    .combo_ram 0x2000507c (NOLOAD) : {
        KEEP(*/input/combo.o(.bss*))
        KEEP(*/input/actions.o(.bss*))
        KEEP(*/input/remap.o(.bss*))
    }
    .haptic_state 0x20005278 (NOLOAD) : { KEEP(*/haptics/engine.o(.bss*)) }
    .pulse_requests 0x2000592c (NOLOAD) : {
        KEEP(*/haptics/pulse.o(.bss*))
        KEEP(*/haptics/stats.o(.bss*))
        KEEP(*/haptics/stream.o(.bss*))
    }
    .rumble_state 0x2000595c (NOLOAD) : {
        KEEP(*/haptics/bands.o(.bss*))
        KEEP(*/haptics/rumble.o(.bss*))
        KEEP(*/haptics/duty.o(.bss*))
        KEEP(*/haptics/playback.o(.bss*))
    }
    .grip_state 0x20005d88 (NOLOAD) : { KEEP(*/haptics/grips.o(.bss*)) }
    .tones 0x20005d98 (NOLOAD) : { KEEP(*/haptics/tone.o(.bss*)) }
    .controller_state 0x20005e38 (NOLOAD) : { KEEP(*/protocol/controller.o(.bss*)) }
    .protocol_pending 0x20005e40 (NOLOAD) : { KEEP(*/protocol/signals.o(.bss*)) }
    .transfer_ram 0x20005e4c (NOLOAD) : { KEEP(*/protocol/transfer.o(.bss.transfer)) }
    .website_state 0x2000625c (NOLOAD) : { KEEP(*/protocol/keyboard.o(.bss*)) }
    .link_ram 0x20006278 (NOLOAD) : { KEEP(*/protocol/link.o(.bss*)) }
    .transport_ram 0x2000629c (NOLOAD) : {
        KEEP(*/protocol/transport.o(.bss*))
        KEEP(*/protocol/buffers.o(.bss*))
    }
    .commands 0x200064b0 (NOLOAD) : { */protocol/dispatch.o(.bss*) }
    .control_ram 0x200066b4 (NOLOAD) : { KEEP(*/protocol/output.o(.bss*)) }
    .pending_model 0x200066d6 (NOLOAD) : { KEEP(*/protocol/factory.o(.bss*)) }
    .notices_ram 0x200066d8 (NOLOAD) : { KEEP(*/protocol/notices.o(.bss*)) }
    .key_state 0x200067b4 (NOLOAD) : { KEEP(*/protocol/key_events.o(.bss*)) }
    .reports_ram 0x200067bd (NOLOAD) : {
        KEEP(*/protocol/keyboard_state.o(.bss*))
        KEEP(*/protocol/readings.o(.bss*))
    }
    .subscriptions 0x200067f2 (NOLOAD) : { KEEP(*/protocol/snapshot.o(.bss*)) }
    .prior_keys 0x20006874 (NOLOAD) : { KEEP(*/protocol/legacy_reports.o(.bss.previous*)) }
    .stream_ram 0x2000687c (NOLOAD) : { KEEP(*/protocol/events.o(.bss*)) }
    .trace_ram 0x20006a4c (NOLOAD) : {
        KEEP(*/protocol/log.o(.bss*))
        KEEP(*/protocol/legacy_reports.o(.bss*))
        KEEP(*/protocol/legacy.o(.bss*))
    }
    .mapping_flags 0x20006f34 (NOLOAD) : { KEEP(*/storage/load.o(.bss.mapping_failed .bss.mapping_pending)) }
    .device_data 0x20006f38 (NOLOAD) : { KEEP(*/storage/state.o(.bss*)) }
    .saved_targets 0x20007054 (NOLOAD) : { KEEP(*/storage/load.o(.bss*)) }
    .configuration_ram 0x2000705c (NOLOAD) : {
        KEEP(*/storage/queue.o(.bss*))
        KEEP(*/storage/changes.o(.bss*))
    }
    .lighting_cache_ram 0x200072aa (NOLOAD) : { KEEP(*/storage/lighting.o(.bss*)) }
    .mode_control_ram 0x200073ac (NOLOAD) : { KEEP(*/protocol/mode_control.o(.bss*)) }
    .indication_state 0x200073b8 (NOLOAD) : { KEEP(*/lighting/indication.o(.bss*)) }
    .dock_ram 0x20007420 (NOLOAD) : {
        KEEP(*/protocol/feedback.o(.bss*))
        KEEP(*/protocol/dock_serial.o(.bss*))
        KEEP(*/protocol/dock.o(.bss*))
    }
    .factory_ram 0x20007510 (NOLOAD) : { KEEP(*/system/factory.o(.bss*)) }
    .motor_test_state 0x20007520 (NOLOAD) : { KEEP(*/haptics/test.o(.bss*)) }
    .display_state 0x2000753c (NOLOAD) : { KEEP(*/lighting/display.o(.bss*)) }
    .sequence_state 0x200077ea (NOLOAD) : {
        KEEP(*/system/sequence.o(.bss*))
        KEEP(*/system/power_poll.o(.bss*))
        KEEP(*/system/power_modes.o(.bss*))
    }
    .power_state 0x20007802 (NOLOAD) : { KEEP(*/system/power_state.o(.bss*)) }
    .power_pending 0x20007818 (NOLOAD) : { KEEP(*/system/requests.o(.bss*)) }
    .companion_state 0x20007821 (NOLOAD) : { KEEP(*/system/companion_power.o(.bss*)) }
    .wake_flags 0x20007823 (NOLOAD) : { KEEP(*/system/wake.o(.bss*)) }
    .sleep_timers 0x20007828 (NOLOAD) : {
        KEEP(*/system/sleep.o(.bss*))
        KEEP(*/system/sleep_policy.o(.bss*))
    }
    .mapping_runtime 0x2000783d (NOLOAD) : { KEEP(*/mapping/engine.o(.bss*)) }
    .previous_reports 0x20007b48 (NOLOAD) : { KEEP(*/mapping/output.o(.bss*)) }
    .trigger_zones 0x20007b50 (NOLOAD) : { KEEP(*/mapping/config.o(.bss.trigger_zones .bss.next_trigger)) }
    .stick_zones 0x20007e54 (NOLOAD) : { KEEP(*/mapping/rebuild.o(.bss*)) }
    .active_config 0x2000859c (NOLOAD) : { KEEP(*/mapping/config.o(.bss*)) }
    .trigger_states 0x20009a30 (NOLOAD) : { KEEP(*/mapping/buttons.o(.bss*)) }
    .motion_state 0x20009a34 (NOLOAD) : { KEEP(*/mapping/motion.o(.bss*)) }
    .curve_state 0x20009aa4 (NOLOAD) : { KEEP(*/mapping/curves.o(.bss*)) }
    .lib_ram 0x20009c6c (NOLOAD) : { *.a:*(.bss* COMMON) }
    .mapping_notice 0x2000a930 (NOLOAD) : { KEEP(*/protocol/profiles.o(.bss*)) }
    .profile_update 0x2000a934 (NOLOAD) : { KEEP(*/protocol/profile_write.o(.bss*)) }
    .cached_snapshot 0x2000b940 (NOLOAD) : { KEEP(*/protocol/profile_read.o(.bss*)) }
    .upload_ram 0x2000c944 (NOLOAD) : { KEEP(*/protocol/transfer.o(.bss.uploads)) }
}
