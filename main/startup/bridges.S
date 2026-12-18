/* The two code regions are outside Thumb BL range. Keep one shared
 * far branch per destination, in the order used by the factory linker. */
.syntax unified
.thumb

.macro bridge name, target
    .global \name
    .type \name, %function
    .thumb_func
\name:
    .inst.w 0xf85ff000     /* ldr.w pc, [pc, #-0] (GAS normalizes -0 to +0). */
    .word \target
    .size \name, . - \name
.endm

.section .to_ram, "ax", %progbits
.balign 4
bridge queue_count, ram_queue_count
bridge filter_axes, ram_filter_axes
bridge correct_radius, ram_correct_radius
bridge calibration_update, process_calibration
bridge queue_push, ram_queue_push
bridge configure_clocks, ram_clock_init
bridge queue_pop, ram_queue_pop
bridge queue_peek, ram_queue_peek
bridge transform_axes, ram_transform_axes
bridge merge_actions, ram_merge_actions
bridge eval_curve, ram_eval_curve

.section .to_flash, "ax", %progbits
.balign 4
bridge flash_update_record, update_record
bridge flash_gyro_end, gyro_end
bridge flash_RCC_HSICmd, RCC_HSICmd
bridge flash_stick_cancel, stick_cancel
bridge flash_calibration_finish, calibration_finish
bridge flash_play_pulse, play_pulse
bridge flash_trace_output, trace_output
bridge flash_queue_notice, queue_notice
bridge flash_RCC_DeInit, RCC_DeInit
bridge flash_profile_end, profile_end
bridge flash_trigger_guard_init, trigger_guard_init
bridge flash_divide, __aeabi_ldivmod
bridge flash_calibration_cancel, calibration_cancel
bridge flash_gyro_begin, gyro_begin
bridge flash_MH_RCC_PLLConfig, MH_RCC_PLLConfig
bridge flash_gyro_reset, gyro_reset
bridge flash_gyro_take_change, gyro_take_change
bridge flash_gyro_ready, gyro_ready
bridge flash_FLASH_SetLatency, FLASH_SetLatency
bridge flash_RCC_PLLCmd, RCC_PLLCmd
bridge flash_RCC_PCLK2Config, RCC_PCLK2Config
bridge flash_RCC_LSICmd, RCC_LSICmd
bridge flash_trigger_stops, trigger_stops
bridge flash_gyro_record, gyro_record
bridge flash_memset, memset
bridge flash_signal_factory_result, signal_factory_result
bridge flash_gyro_adjustments, gyro_adjustments
bridge flash_trigger_guard_update, trigger_guard_update
bridge flash_indicate_calibration, indicate_calibration
bridge flash_settings, settings
bridge flash_record_event, record_event
bridge flash_stick_center_mask, stick_center_mask
bridge flash_RCC_SYSCLKConfig, RCC_SYSCLKConfig
bridge flash_stick_limits, stick_limits
bridge flash_trigger_load, trigger_load
bridge flash_profile_begin, profile_begin
bridge flash_filter_mouse, filter_mouse
bridge flash_publish_gyro, publish_gyro
bridge flash_RCC_GetFlagStatus, RCC_GetFlagStatus
bridge flash_mouse_delta, mouse_delta
bridge flash_RCC_PCLK1Config, RCC_PCLK1Config
bridge flash_gyro_load, gyro_load
bridge flash_gyro_offsets, gyro_offsets
bridge flash_RCC_HCLKConfig, RCC_HCLKConfig
bridge flash_stick_apply_radius, stick_apply_radius
bridge flash_trigger_limits, trigger_limits
bridge flash_stick_auto_center, stick_auto_center
bridge flash_trace_log, trace_log
bridge flash_memcpy, memcpy
bridge flash_stick_centered, stick_centered
bridge flash_stick_finish, stick_finish
bridge flash_calibration_begin, calibration_begin
bridge flash_stick_near_center, stick_near_center
bridge flash_gyro_complete, gyro_complete
bridge flash_RCC_HSEConfig, RCC_HSEConfig
