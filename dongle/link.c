/* Radio restarts while no frame arrives, and the per-tick channel hop. */
#include "driver.h"
#include "radio.h"
#include "pairing.h"
#include "channels.h"
#include "link.h"
#include "scheduler.h"
#include "radio_timing.h"

/* Without an accepted frame for IDLE_LIMIT_MS the receiver restarts its
 * radio, then again after each retry interval. */
enum { IDLE_LIMIT_MS = 18, LINKED_RETRY_MS = 4, PAIRING_RETRY_MS = 1 };

volatile int idle_time_ms;
static u32 last_tick;
u8 link_established;
static u8 alternate;

void tick_connected(void)
{
    commit_response();
    /* While transmitting, tx_done will resume listening. */
    int transmitting = phase == TX_SENDING;
    channel_index = next_hop(channel_index);
    if (!transmitting)
        listen();
}

void service_radio(void)
{
    power_tick();
    if (clock_time_exceed(last_tick, 1000)) {
        last_tick = clock_time();
        ++idle_time_ms;
        if (idle_time_ms > IDLE_LIMIT_MS) {
            if (!pairing) {
                idle_time_ms = IDLE_LIMIT_MS - LINKED_RETRY_MS;
                use_access_code(receiver_id, DATA_ACCESS_TAG);
            } else {
                idle_time_ms = IDLE_LIMIT_MS - PAIRING_RETRY_MS;
                if (alternate) {
                    alternate = 0;
                    use_access_code(pairing_access_code, PAIR_ACCESS_TAG);
                } else {
                    alternate = 1;
                    use_access_code(receiver_id, DATA_ACCESS_TAG);
                }
                rf_set_tx_rx_off();
                if (power_ctrl_state == SETTLE_FAST) {
                    power_ctrl_state = SETTLE_RESTORE;
                    radio_power();
                    start_response(1);
                } else {
                    power_ctrl_state = SETTLE_RESTORE;
                    radio_power();
                    tune(channel_index);
                    rf_set_rxmode();
                }
            }
        }
    }
}
