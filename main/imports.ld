/* Thumb entry points outside the ranges reconstructed so far. */
SystemInit = 0x080113f9;
debug_putc = 0x080136c1;

board_init = 0x080115d1;
devices_init = 0x08011635;
status_init = 0x08011d41;
services_init = 0x08011651;
wait_for_startup = 0x080117d9;
scheduler_run = 0x08011b09;

NMI_Handler = 0x080126f9;
HardFault_Handler = 0x08012759;
MemManage_Handler = 0x0801276d;
BusFault_Handler = 0x08012771;
UsageFault_Handler = 0x08012775;
SVC_Handler = 0x08012779;
DebugMon_Handler = 0x0801277d;
PendSV_Handler = 0x08012781;
USB_LP_CAN1_RX0_IRQHandler = 0x08012785;
TIM2_IRQHandler = 0x08013045;
TIM3_IRQHandler = 0x08013069;
USART1_IRQHandler = 0x080134a1;
USART3_IRQHandler = 0x08013709;
USBWakeUp_IRQHandler = 0x08012789;
TIM5_IRQHandler = 0x0801308d;
TIM6_IRQHandler = 0x080130b1;
TIM7_IRQHandler = 0x080130d5;
DMA2_Channel1_IRQHandler = 0x08012791;
DMA2_Channel4_5_IRQHandler = 0x080127d1;

register_device_commands = 0x0801e10d;
register_output_commands = 0x0801eee9;
register_calibration_commands = 0x0801f139;
register_settings_commands = 0x0801f5e5;
register_profile_commands = 0x0801eb81;
register_test_commands = 0x0801f359;
handle_legacy = 0x08020c1d;
