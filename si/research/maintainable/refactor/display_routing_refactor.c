/* Natural source-only implementation of command 0x32 display routing.
 * Deliberately ONLY this command's frame path. Do not substitute for the
 * entire board parser at 0x1e0436e (other commands are not implemented here).
 */
#include <stdint.h>
extern uint8_t stock_game[], stock_config[];
extern int stock_memcmp(const void *, const void *, unsigned);
extern void *stock_memcpy(void *, const void *, unsigned);
extern unsigned stock_model_id(void);
extern void stock_reply_status(unsigned command, unsigned status);
extern void animation_select_native(unsigned bank, unsigned mode);
extern void animation_select_default_native(unsigned bank);
extern void stock_select_guarded(unsigned bank);

enum {
    FRAME_BYTES = 32, DISPLAY_COMMAND = 0x32, DISPLAY_STATUS = 1,
    DISPLAY_CACHE = 100, DISPLAY_ENABLED = 96, SELECTED_BANK = 9
};

unsigned display_checksum_native(const uint8_t *start) {
    unsigned sum = 0;
    if (start) {
        for (unsigned i = 0; i < 29; ++i)
            sum += *(const volatile uint8_t *)(start + i);
    }
    return (uint8_t)sum;
}

void display_frame_native(const uint8_t *frame, unsigned length) {
    const volatile uint8_t *f = frame;
    if (!f || length != FRAME_BYTES || f[0] != 0x5a || f[1] != 0xa5 ||
        f[3] != FRAME_BYTES || display_checksum_native(frame + 2) != f[31])
        return;
    if (f[2] != DISPLAY_COMMAND || f[6] > 1) return;
    const uint8_t *payload = frame + 4;
    uint8_t *cache = stock_config + DISPLAY_CACHE;
    if (!stock_memcmp(payload, cache, 5)) {
        stock_reply_status(DISPLAY_COMMAND, DISPLAY_STATUS);
        return;
    }
    stock_memcpy(cache, payload, 5);
    unsigned enabled = f[6];
    *(volatile uint32_t *)(stock_config + DISPLAY_ENABLED) = enabled;

    unsigned bank = 0;
    switch (f[8]) {
    case 0:
        stock_select_guarded(17);
        goto reply;
    case 1: {
        unsigned model = stock_model_id();
        animation_select_native(model == 144 ? 18 : model == 145 ? 20 : 1, 1);
        goto reply;
    }
    case 2:
        bank = *(volatile uint8_t *)(stock_game + SELECTED_BANK);
        break;
    case 4:
        goto reply;
    case 5:
        stock_select_guarded(8);
        goto reply;
    default:
        break;
    }
    if (*(volatile uint32_t *)(stock_config + DISPLAY_ENABLED)) {
        unsigned transport = f[5];
        if (transport == 0 || transport == 2 || transport == 3) {
            unsigned group = f[4] & 15u;
            unsigned base_bank;
            switch (group) {
            case 4: base_bank = 6; break;
            case 3: base_bank = 4; break;
            case 1: base_bank = 2; break;
            default: base_bank = 14; break;
            }
            bank = base_bank == 14 ? base_bank : base_bank + (transport != 2);
        } else if (transport == 1) {
            unsigned packed = f[7];
            bank = ((packed & 14u) >= 2 || packed >= 16) ? 0 : 9;
        } else goto reply;
    } else {
        unsigned power = f[7] >> 4;
        if (power == 2) {
            unsigned model = stock_model_id();
            animation_select_native(model == 144 ? 19 : model == 145 ? 21 : 13, 1);
            goto reply;
        }
        if (power == 1) {
            unsigned level = f[7] & 15u;
            bank = level < 2 ? 10 : level < 4 ? 11 : 12;
        }
    }
    animation_select_default_native((uint8_t)bank);
reply:
    stock_reply_status(DISPLAY_COMMAND, DISPLAY_STATUS);
}
