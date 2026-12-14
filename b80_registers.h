#ifndef F5_B80_REGISTERS_H
#define F5_B80_REGISTERS_H
#include "platform.h"

/* Width is part of each access. Based on chip/B80/drivers/register.h.
 * Numeric names are retained for fields without a reliable identification.
 * Keep the control endpoint separate from the numbered data endpoints. */
#define UART_RX_TIMEOUT1   REG8(0x80009b)
#define UART_STATUS1       REG8(0x80009e)
#define UART_STATE         REG8(0x80009f)
#define USB_CTRL_PTR       REG8(0x800100)
#define USB_CTRL_DATA      REG8(0x800101)
#define USB_CTRL_STATUS    REG8(0x800102)
#define USB_CTRL_IRQ       REG8(0x800103)
#define USB_MDEV           REG8(USB_MDEV_ADDR)
#define USB_HOST_CONNECTED REG8(USB_HOST_CONNECTED_ADDR)
#define USB_SUSPEND_CAL    REG8(0x80010c)
#define USB_EP_ENABLE      REG8(0x80010e)
#define USB_EP_PTR(ep)     REG8(0x800110 + (ep))
#define USB_EP_DATA(ep)    REG8(0x800118 + (ep))
#define USB_EP_CTRL(ep)    REG8(0x800120 + (ep))
#define USB_EP_BUFFER(ep)  REG8(0x800128 + (ep))
#define USB_ISO_MODE       REG8(0x800138)
#define USB_IRQ            REG8(0x800139)

#define GPIO_B_IN            REG8(GPIO_B_IN_ADDR)
#define GPIO_B_OUTPUT_ENABLE REG8(0x80050a)
#define GPIO_WAKEUP_IRQ      REG8(0x800574)
#define TIMER_CTRL           REG32(TIMER_CTRL_ADDR)
#define TIMER_STATUS         REG8(0x800623)
#define TIMER2_TICK          REG32(0x800638)
#define IRQ_MASK             REG32(0x800640)
#define IRQ_ENABLE           REG8(0x800643)
#define IRQ_SOURCE           REG32(IRQ_SOURCE_ADDR)
#define SYSTEM_TICK          REG32(SYSTEM_TICK_ADDR)
#define SYSTEM_IRQ_MASK      REG8(0x800748)
#define SYSTEM_CTRL          REG8(0x80074a)

#define DMA3_ADDRESS   REG16(0x800c0c)
#define DMA_ENABLE     REG8(0x800c20)
#define DMA_IRQ_MASK   REG8(0x800c21)
#define DMA_RX_READY   REG8(0x800c26)
#define RF_ACCESS_CODE REG32(0x800408)
#define RF_ACCESS_BYTE REG8(0x80040c)
#define RF_LL_CTRL0    REG8(0x800f02)
#define RF_LL_CTRL3    REG8(0x800f16)
#define RF_START_TICK  REG32(0x800f18)
#define RF_IRQ_MASK    REG16(0x800f1c)
#define RF_IRQ_STATUS  REG16(0x800f20)
#define RF_WAIT_TICKS  REG32(0x800f28)

enum {
    RF_IRQ_RX = 1,
    RF_IRQ_TX = 2,
    RF_IRQ_TIMEOUT = 0x400,
    USB_EP_BUSY = 1,
    USB_IRQ_SETUP = 0x10,
    USB_IRQ_DATA = 0x20,
    USB_IRQ_STATUS = 0x40
};

#endif
