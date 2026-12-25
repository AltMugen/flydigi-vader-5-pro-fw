#ifndef SI_USB_DISPATCH_H
#define SI_USB_DISPATCH_H
#include "si/board.h"
#include "si/switch_control.h"
enum {SI_USB_PACKET_SIZE=64};
typedef struct {
    void *context;
    void (*send)(void *,const uint8_t packet[64]);
    void (*delay_ticks)(void *,unsigned);
    /* Optional external subcommand handler, used when no reconstructed
     * SiSwitchControl is bound. For tests and staged integration only. */
    void (*switch_subcommand)(void *,const uint8_t packet[64],uint8_t response[64],
                               uint8_t *reply_pending);
    void (*refresh_serial_config)(void *);
} SiUsbHooks;
typedef struct {
    SiBoard *board;
    SiSwitchControl *switch_control; /* optional recovered subcommand engine */
    SiUsbHooks hooks;
    uint8_t rx_ready,rx_index;           /* +0,+1 */
    uint8_t rx_bank[2][64];              /* +2732, +2796 */
    uint8_t current[64],response[64];    /* +1436, +1692 */
    uint8_t serial[13];                  /* +695 */
    uint8_t identity[6];                 /* +644 */
    uint8_t switch_rumble[10];           /* +804 */
    uint8_t status43;                    /* +43 */
    uint8_t service_inhibit;             /* +96 */
    uint8_t switch_state,report_id,subcommand; /* +120,+121,+123 */
    uint8_t status_340;                  /* +340 */
    uint8_t switch_ready;                /* +520 */
    uint8_t reply_pending;               /* +524 */
    uint8_t ack_pending;                 /* +528 */
    uint32_t flags_332;                  /* +332 (distinct from +328 and +360) */
} SiUsbState;

void si_usb_load_serial(SiUsbState *s);
bool si_usb_send_response(SiUsbState *s);
void si_usb_status81(SiUsbState *s);
bool si_usb_dispatch_pending(SiUsbState *s);
#endif
