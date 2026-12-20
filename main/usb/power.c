#include "usb/hardware.h"
#include "usb/control.h"
#include "usb/io.h"

volatile uint32_t usb_state;

uint8_t usb_allow_suspend = 1;
volatile uint32_t saved_endpoints[8];
static volatile struct {
    uint8_t state;
    uint8_t ticks;
} resume;
static volatile uint32_t remote_wakeup;

UsbResult usb_power_on(void)
{
    USB_CONTROL = USB_FORCE_RESET;
    usb_interrupt_mask = 0;
    USB_CONTROL = 0;
    (void)USB_STATUS;
    usb_set_status(0);
    usb_interrupt_mask = USB_RESET | USB_SUSPEND | USB_WAKEUP;
    USB_CONTROL = usb_interrupt_mask;
    return USB_OK;
}

void usb_suspend(void)
{
    uint16_t control = USB_CONTROL;
    for (unsigned i = 0; i < 8; ++i)
        saved_endpoints[i] = (uint16_t)USB_EP(i);

    control |= USB_RESET;
    USB_CONTROL = control;
    USB_CONTROL = control | USB_FORCE_RESET;
    control &= ~USB_FORCE_RESET;
    USB_CONTROL = control;
    while (!(USB_STATUS & USB_RESET))
        ;
    USB_STATUS = (uint16_t)~USB_RESET;

    for (unsigned i = 0; i < 8; ++i)
        USB_EP(i) = (uint16_t)saved_endpoints[i];
    USB_CONTROL = control | USB_FORCE_SUSPEND;
    control = USB_CONTROL;
    control |= USB_LOW_POWER;
    USB_CONTROL = control;
}

static inline void leave_suspend(void)
{
    uint16_t control = USB_CONTROL;
    control &= ~USB_LOW_POWER;
    USB_CONTROL = control;
    USB_CONTROL = USB_IRQ_MASK;
}

void usb_resume(uint8_t event)
{
    uint16_t control;
    if (event != RESUME_TICK)
        resume.state = event;
    switch (resume.state) {
        case RESUME_EXTERNAL:
            if (!remote_wakeup) {
                leave_suspend();
                resume.state = RESUME_OFF;
            } else {
                resume.state = RESUME_SIGNAL;
            }
            break;
        case RESUME_INTERNAL:
            leave_suspend();
            resume.state = RESUME_START;
            remote_wakeup = 1;
            break;
        case RESUME_DELAYED:
            resume.ticks = 2;
            resume.state = RESUME_WAIT;
            break;
        case RESUME_WAIT:
            --resume.ticks;
            if (!resume.ticks)
                resume.state = RESUME_START;
            break;
        case RESUME_START:
            control = USB_CONTROL;
            control |= USB_RESUME;
            USB_CONTROL = control;
            resume.state = RESUME_SIGNAL;
            resume.ticks = 10;
            break;
        case RESUME_SIGNAL:
            --resume.ticks;
            if (!resume.ticks) {
                control = USB_CONTROL;
                control &= ~USB_RESUME;
                USB_CONTROL = control;
                resume.state = RESUME_OFF;
                remote_wakeup = 0;
            }
            break;
        default:
            resume.state = RESUME_OFF;
            break;
    }
}
