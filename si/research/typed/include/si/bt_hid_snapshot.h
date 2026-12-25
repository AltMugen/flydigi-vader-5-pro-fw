#ifndef SI_BT_HID_SNAPSHOT_H
#define SI_BT_HID_SNAPSHOT_H
#include "si/usb_dispatch_snapshot.h"
/* Only the matched-handle, non-signalling HID CID route of the
 * stock packet dispatcher. Other routes are explicitly not handled here. */
typedef enum { SI_BT_OUTPUT_OTHER_ROUTE, SI_BT_OUTPUT_CONSUMED, SI_BT_OUTPUT_TRUNCATED } SiBtOutputResult;
typedef struct {
    void *ctx;
    void (*switch_subcommand)(void*,const uint8_t*,size_t); /* 0x1e05e4e */
    void (*send)(void*,const uint8_t*,size_t); /* BT ACL payload, 0x1e17e94 */
} SiBtOutputHooks;
void si_bt_hid_handshake_snapshot(uint8_t *state,uint8_t value,SiBtOutputHooks hooks);
SiBtOutputResult si_bt_hid_output_snapshot(uint8_t *state,uint8_t *config,uint8_t histories[2],
    const uint8_t *frame,size_t length,SiBtOutputHooks hooks);
SiBtOutputResult si_bt_hid_output_bound(uint8_t *state,uint8_t *config,uint8_t histories[2],
    const uint8_t *frame,size_t length,SiSwitchControlHooks hooks);
#endif
