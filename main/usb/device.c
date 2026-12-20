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

uint8_t usb_serial[26] = {26, 3, 'M', 0, 'H', 0, ' ', 0, ' ', 0, ' ', 0};
volatile uint16_t usb_irq;
volatile uint8_t usb_frames;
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

static void hex_string(uint32_t value, uint8_t *dest, uint8_t digits)
{
    for (uint8_t i = 0; i < digits; ++i) {
        uint8_t digit = value >> 28;
        dest[2 * i] = digit < 10 ? '0' + digit : 'A' + digit - 10;
        dest[2 * i + 1] = 0;
        value <<= 4;
    }
}

void usb_read_serial(void)
{
    /* 96-bit unique device ID. */
    const uint32_t *uid = (const uint32_t *)0x1ffff7e8u;
    uint32_t middle = uid[1];
    uint32_t id = uid[0] + uid[2];
    if (id) {
        hex_string(id, usb_serial + 2, 8);
        hex_string(middle, usb_serial + 18, 4);
    }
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
 * enabled. usb_irq is read again for every source, because the transfer
 * handler refreshes it. */
static inline bool pending(uint16_t flag)
{
    return usb_irq & flag & enabled_sources;
}

void usb_interrupt(void)
{
    usb_irq = USB_STATUS;
    if (pending(USB_TRANSFER)) {
        usb_transfer_irq();
    }
    if (pending(USB_RESET)) {
        USB_STATUS = (uint16_t)~USB_RESET;
        hid_properties.reset();
    }
    if (pending(USB_ERROR))
        USB_STATUS = (uint16_t)~USB_ERROR;
    if (pending(USB_WAKEUP)) {
        USB_STATUS = (uint16_t)~USB_WAKEUP;
        usb_resume(RESUME_EXTERNAL);
    }
    if (pending(USB_SUSPEND)) {
        if (usb_allow_suspend)
            usb_suspend();
        else
            usb_resume(RESUME_DELAYED);
        USB_STATUS = (uint16_t)~USB_SUSPEND;
    }
    if (pending(USB_SOF)) {
        USB_STATUS = (uint16_t)~USB_SOF;
        ++usb_frames;
    }
    if (pending(USB_ESOF)) {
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
