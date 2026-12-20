#include "usb/device.h"
#include "driver/irq.h"
#include "startup/interrupts.h"
#include "usb/descriptors.h"
#include "usb/io.h"
#include "usb/power.h"
#include "usb/transfer.h"
#include <stm32f10x_exti.h>
#include <stm32f10x_gpio.h>
#include <stm32f10x_rcc.h>
#include <misc.h>
#include <stdbool.h>

const UsbCallback usb_in_handlers[7] = {usb_noop, usb_noop, usb_noop, usb_noop,
                                        usb_noop, usb_noop, usb_noop};
const UsbCallback usb_out_handlers[7] = {usb_noop, usb_noop, usb_noop, usb_noop,
                                         usb_noop, usb_noop, usb_noop};

/* Counts start-of-frame interrupts. Kept from the factory image, unused. */
static volatile uint8_t usb_frames;
/* The interrupt sources that are enabled in the controller. */
static uint16_t enabled_sources;

void usb_set_interrupts(uint16_t sources)
{
    enabled_sources = sources;
    USB_CONTROL = sources;
}

void usb_enable_interrupts(void)
{
    USB_STATUS = 0;
    usb_set_interrupts(USB_IRQ_MASK);
}

void usb_hardware_init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    {
        GPIO_InitTypeDef pins;
        pins.GPIO_Pin = GPIO_Pin_11 | GPIO_Pin_12;
        pins.GPIO_Speed = GPIO_Speed_50MHz;
        pins.GPIO_Mode = GPIO_Mode_AF_PP;
        GPIO_Init(GPIOA, &pins);
    }

    /* Changes the grouping that irq_init() set. driver/irq.h says what that
     * does to the interrupts enabled so far. */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
    irq_enable(USB_LP_CAN1_RX0_IRQn, IRQ_PRIORITY_USB);
    irq_enable(USBWakeUp_IRQn, IRQ_PRIORITY_USB_WAKEUP);

    RCC_USBCLKConfig(0x80400000);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USB, ENABLE);
    usb_init();
    USB_CONNECT = 1;
}

/* An interrupt source is served when the controller reports it and it is
 * enabled. */
static inline bool pending(uint16_t irq, uint16_t flag)
{
    return irq & flag & enabled_sources;
}

void usb_interrupt(void)
{
    uint16_t irq = USB_STATUS;
    if (pending(irq, USB_TRANSFER)) {
        irq = usb_transfer_irq();
    }
    if (pending(irq, USB_RESET)) {
        USB_STATUS = (uint16_t)~USB_RESET;
        hid_properties.reset();
    }
    if (pending(irq, USB_ERROR))
        USB_STATUS = (uint16_t)~USB_ERROR;
    if (pending(irq, USB_WAKEUP)) {
        USB_STATUS = (uint16_t)~USB_WAKEUP;
        usb_resume(RESUME_EXTERNAL);
    }
    if (pending(irq, USB_SUSPEND)) {
        if (usb_allow_suspend)
            usb_suspend();
        else
            usb_resume(RESUME_DELAYED);
        USB_STATUS = (uint16_t)~USB_SUSPEND;
    }
    if (pending(irq, USB_SOF)) {
        USB_STATUS = (uint16_t)~USB_SOF;
        ++usb_frames;
    }
    if (pending(irq, USB_ESOF)) {
        USB_STATUS = (uint16_t)~USB_ESOF;
        usb_resume(RESUME_TICK);
    }
}

/* The two USB vectors of the table in startup/reset.S. */
void USB_LP_CAN1_RX0_IRQHandler(void)
{
    usb_interrupt();
}

void USBWakeUp_IRQHandler(void)
{
    EXTI_ClearITPendingBit(EXTI_Line18);
}
