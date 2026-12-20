#include "usb/power.h"
#include "usb/io.h"

volatile UsbState usb_state;

const bool usb_allow_suspend = true;
/* What suspend and resume remember. The interrupt is the only writer. */
static volatile struct {
    /* The step of leaving suspend, and the start-of-frame ticks left in it. */
    ResumeState state;
    uint8_t ticks;
    /* The device asked for the resume in progress, so the resume signal has
     * to be driven and then taken off the bus. */
    bool remote_wakeup;
    /* The endpoint registers, held across the reset that usb_suspend()
     * forces. */
    uint32_t endpoints[8];
} power;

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
        power.endpoints[i] = (uint16_t)USB_EP(i);

    control |= USB_RESET;
    USB_CONTROL = control;
    USB_CONTROL = control | USB_FORCE_RESET;
    control &= ~USB_FORCE_RESET;
    USB_CONTROL = control;
    while (!(USB_STATUS & USB_RESET))
        ;
    USB_STATUS = (uint16_t)~USB_RESET;

    for (unsigned i = 0; i < 8; ++i)
        USB_EP(i) = (uint16_t)power.endpoints[i];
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

void usb_resume(ResumeState event)
{
    uint16_t control;
    if (event != RESUME_TICK)
        power.state = event;
    switch (power.state) {
        case RESUME_EXTERNAL:
            if (!power.remote_wakeup) {
                leave_suspend();
                power.state = RESUME_OFF;
            } else {
                power.state = RESUME_SIGNAL;
            }
            break;
        case RESUME_INTERNAL:
            leave_suspend();
            power.state = RESUME_START;
            power.remote_wakeup = true;
            break;
        case RESUME_DELAYED:
            power.ticks = 2;
            power.state = RESUME_WAIT;
            break;
        case RESUME_WAIT:
            --power.ticks;
            if (!power.ticks)
                power.state = RESUME_START;
            break;
        case RESUME_START:
            control = USB_CONTROL;
            control |= USB_RESUME;
            USB_CONTROL = control;
            power.state = RESUME_SIGNAL;
            power.ticks = 10;
            break;
        case RESUME_SIGNAL:
            --power.ticks;
            if (!power.ticks) {
                control = USB_CONTROL;
                control &= ~USB_RESUME;
                USB_CONTROL = control;
                power.state = RESUME_OFF;
                power.remote_wakeup = false;
            }
            break;
        default:
            power.state = RESUME_OFF;
            break;
    }
}
