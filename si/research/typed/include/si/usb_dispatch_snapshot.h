#ifndef SI_USB_DISPATCH_SNAPSHOT_H
#define SI_USB_DISPATCH_SNAPSHOT_H
#include "si/usb_dispatch.h"
enum {SI_USB_DISPATCH_STATE_BYTES=4500};
/* Distinct decoder history bytes at 0x72d8 (B) and 0x72d9 (A). */
typedef struct {
    void*ctx;
    void (*send)(void*,const uint8_t*,unsigned);
    void (*delay)(void*,unsigned);
    int (*config_read)(void*,uint16_t,uint8_t*,size_t);
    int (*config_write)(void*,uint16_t,const uint8_t*,size_t);
    void (*refresh_serial)(void*);
    void (*disconnect_bt)(void*);
} SiUsbSnapshotHooks;
/* Stock mailbox, decoded rumble and actual Switch subcommand engine,
 * in a bounded shared RAM snapshot. Config/USB remain mock hooks. */
bool si_usb_dispatch_snapshot(uint8_t state[SI_USB_DISPATCH_STATE_BYTES],
    uint8_t histories[2],SiUsbSnapshotHooks hooks);
void si_gamepad_xinput_dispatch_bound(uint8_t state[SI_USB_DISPATCH_STATE_BYTES],uint8_t histories[2],SiUsbSnapshotHooks hooks);
void si_switch_rumble_snapshot(uint8_t state[SI_USB_DISPATCH_STATE_BYTES],uint8_t histories[2]);
SiSwitchControlResult si_bt_switch_control_snapshot(uint8_t *state,uint8_t histories[2],
    const uint8_t *frame,size_t length,SiSwitchControlHooks hooks);
#endif
