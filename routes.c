/* Report routing and RF setup. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "packet.h"

extern void *memcpy(void *, const void *, unsigned);
extern void *memset(void *, int, unsigned);
extern u8 ef_cache[REPORT_SIZE], ee_pending, last_ef, sending_ef, ready;
extern void clear_ef(void), ee_copy(void);
extern u8 has_ef(void);

extern void begin_pairing(void);
extern u8 pairing_enabled, link_state, known_peer, tx_phase, emi_state[3];
extern volatile u32 rx_wait;
extern u32 state_tick, link_tick;
extern u16 link_timer;

extern u8 host_size, host_packet[45] __attribute__((aligned(4)));
extern u8 byte_sum(const u8 *, unsigned), uart_reply(u8, const void *);
extern int send_other(const u8 *, u8);
extern void remember_output(const u8 *, u8), report_mode(const u8 *, u8),
    report_version(const u8 *, u8);

FN(select_report)
void select_report(void)
{
    if (!sending_ef) {
        if (!ready) {
            u8 send_ef = has_ef() && !last_ef;
            if (send_ef) {
                memcpy(TX_BODY, ef_cache, REPORT_SIZE);
                clear_ef();
                sending_ef = 1;
            } else {
                ee_copy();
                ee_pending = 0;
            }
            ready = 1;
        } else if (ee_pending) {
            ee_copy();
            ee_pending = 0;
        }
    } else {
        if (has_ef()) {
            memcpy(TX_BODY, ef_cache, REPORT_SIZE);
            clear_ef();
        }
    }
}

FN(init_link)
void init_link(void)
{
    u32 token = (tx_settings.id & ~255u) | 1;
    pairing.fields.token = token;
    u8 *p = params.buf;
    p[0] = 4;
    p[3] = token;
    p[4] = token >> 8;
    p[5] = token >> 16;
    p[6] = token >> 24;
    u8 pairing_active;
    if (unit_id.raw == 0 || unit_id.raw == ~0u || __builtin_expect(unit_id.raw == 32, 1)) {
        known_peer = 0;
        begin_pairing();
        pairing_active = pairing_enabled;
        if (!__builtin_expect(!!pairing_active, 1))
            goto paired;
    pairing:
        link_state = LINK_PAIRING;
        state_tick = SYSTEM_TICK;
    } else {
        known_peer = 1;
        pairing_active = pairing_enabled;
        if (pairing_active)
            goto pairing;
    paired:
        link_state = LINK_PAIRED;
        rx_wait = PAIRED_RX_WAIT;
        state_tick = SYSTEM_TICK;
        /* The two incoming paths both have pairing_active == 0. */
        link_timer = pairing_active;
        link_tick = SYSTEM_TICK;
    }
    tx_phase = TX_IDLE;
    ready = 0;
    sending_ef = 0;
    last_ef = 1;
    emi_state[0] = 0;
    emi_state[1] = 0;
    emi_state[2] = 0;
}

FN(handle_output)
void handle_output(const u8 *src, u32 len)
{
    u8 n = len;
    if (n > REPORT_SIZE)
        return;
    host_size = n;
    u8 *p = host_packet;
    memcpy(p, src, n);
    if (__builtin_expect(!p[0], 0)) {
        if (p[1] == 8) {
            p[0] = SYNC_FIRST;
            p[1] = SYNC_SECOND;
            p[2] = CMD_OUTPUT;
            p[REPORT_SIZE - 1] = byte_sum(p + 2, REPORT_SUM_BYTES);
            remember_output(p, REPORT_SIZE);
            uart_reply(REPORT_SIZE, p);
        }
    } else if (__builtin_expect(p[0] == SYNC_FIRST, 1)) {
        if (__builtin_expect(p[1] == SYNC_SECOND, 0)) {
            u8 version_request = p[2] == CMD_VERSION;
            if (p[2] == CMD_MODE) {
                report_mode(p, n);
            } else if (!version_request) {
                p[REPORT_SIZE - 1] = byte_sum(p + 2, REPORT_SUM_BYTES);
                uart_reply(REPORT_SIZE, p);
            } else
                report_version(p, n);
        }
    } else if (p[0] == 0xaa && p[1] == 0xab && p[2] == 17) {
        send_other(p, REPORT_SIZE);
    }
    memset(p, 0, sizeof host_packet);
}
