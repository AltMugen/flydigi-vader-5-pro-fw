#ifndef SI_BOARD_H
#define SI_BOARD_H
#include "si/wire.h"
#include "si/input.h"
#include "si/lighting.h"
#include "si/rumble.h"

typedef enum { SI_GPIO_A, SI_GPIO_B, SI_GPIO_C } SiGpioPort;
typedef struct {
    /* Pure model Platform boundary. No access to device until backend supplied. */
    void *context;
    uint32_t (*gpio_read)(void *, SiGpioPort);
    bool (*p33_read_flag)(void *, unsigned);
    int (*config_read)(void *, uint16_t key, uint8_t *data, size_t length);
    int (*config_write)(void *, uint16_t key, const uint8_t *data, size_t length);
    void (*request_mode_reset)(void *, bool should_disconnect);
    void (*request_update_boot)(void *);
    void (*post_bt_event)(void *, uint32_t);
    SiLedSubmit submit_led;
    /* Optional platform action before mode-record write: disconnect when
     * needed, then one RTOS tick delay. If supplied, reset is called with
     * should_disconnect=false because prepare already performed it. */
    void (*prepare_mode_reset)(void *, bool should_disconnect);
    /* Optional stock animation call boundary for testing board routing. */
    void (*animation_select)(void *,uint8_t index,uint8_t mode);
} SiBoardHal;
typedef struct {
    SiBoardHal hal;
    SiLighting *lighting;
    SiRumbleState *rumble;
    SiMainInput input;
    uint8_t main_raw[SI_MAIN_REPORT_SIZE];
    SiFrame outgoing;
    bool reply_enabled, outgoing_valid;
    uint8_t model_record[32], serial[13];
    uint8_t mode_record[4], boot_mode_action;
    bool model_loaded;
    uint16_t main_version;
    uint8_t mode, mode_selected, connection_gate, link_state, disconnect_pending;
    uint32_t control_flags, pending_mode, mode_flags;
    uint8_t mode_status, mode_extra[2], mode_aux;
    uint8_t pairing_requested, exchange_control; /* shared stock RAM byte 0x29bc */
    bool display_enabled;
    uint8_t display[5];
    uint8_t animation_upload[400], color_upload[100];
    SiChunkAssembler animation_chunks, color_chunks;
} SiBoard;
void si_board_init(SiBoard *b, SiBoardHal hal, SiLighting *lighting, SiRumbleState *rumble);
void si_board_load_model(SiBoard *b);
uint8_t si_board_model(SiBoard *b);
void si_board_stage_tx(SiBoard *b, const void *data, size_t length);
int si_board_finish_reply(SiBoard *b, SiFrame *frame);
void si_board_reply_status(SiBoard *b, uint8_t cmd, uint8_t status);
uint32_t si_board_read_buttons(SiBoard *b);
void si_board_build_exchange_reply(SiBoard *b);
int si_board_save_mode_record(SiBoard *b, uint8_t action);
bool si_board_consume_mode_record(SiBoard *b);
void si_board_select_mode(SiBoard *b, uint8_t group, uint8_t action);
void si_board_apply_display(SiBoard *b, const uint8_t display[5]);
bool si_board_dispatch_frame(SiBoard *b, const SiFrame *frame, size_t size);
#endif
