#ifndef SI_SWITCH_CONTROL_H
#define SI_SWITCH_CONTROL_H
#include "si/board.h"
#include "si/hid.h"
enum {SI_SWITCH_REPLY_PAYLOAD=49,SI_SWITCH_REPLY_PACKET=59};
typedef struct {
    void *context;
    /* Stock BT send receives packet bytes from offset1 and length58. */
    void (*send_bt)(void *,const uint8_t *,size_t);
    void (*disconnect_bt)(void *);
} SiSwitchControlHooks;
typedef struct {
    SiBoard *board;
    SiSwitchControlHooks hooks;
    SiSwitchHid hid;
    bool usb;                           /* +520 */
    uint8_t reply[64];                  /* +1692; only first49 overwritten */
    uint8_t usb_pending,usb_ack_pending; /* +524,+528 */
    uint8_t identity[6],peer[6],pairing_value[16]; /* +644,+626,+772 */
    uint8_t spi_6000[192],spi_8000[64];  /* +3444,+1756 */
    uint8_t mcu_status[8];               /* +4364 */
    uint8_t rumble_packet[10];           /* +804 */
    uint8_t report_id,reply_state,player_light; /* +121,+122,+43 */
    uint8_t mcu_enabled,mcu_subcommand; /* +532,+127 */
    uint8_t flag_536,flag_128,imu_enabled,pairing_stage; /* +536,+128,+129,+324 */
    uint8_t disconnect_request,connected_aux; /* +496,+444 */
    uint32_t flags_332,bt_sent;          /* +332,+452 */
    uint16_t spi_address;                /* +220 */
    uint8_t spi_length;                 /* +126 */
} SiSwitchControl;
typedef enum {SI_SWITCH_NO_REPLY,SI_SWITCH_REPLY,SI_SWITCH_INVALID_LENGTH} SiSwitchControlResult;

void si_switch_init_virtual_spi(SiSwitchControl*s,const uint8_t serial[13]);
SiSwitchControlResult si_switch_control_dispatch(SiSwitchControl*s,
                                                  const uint8_t *packet,size_t size);
#endif
