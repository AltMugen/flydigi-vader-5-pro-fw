/* Stock RF application entry point. Addresses bind to the original SDK layout. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "storage.h"
#include "packet.h"

extern u8 config[], blt_miscParam[];
extern u32 unit_record;
extern u16 watchdog_period;
extern void cpu_sleep_wakeup_32k_rc(u32, u32, u32, u32);
extern u32 pm_tim_recover_32k_rc(u32);
extern void (*sleep_hook)(u32, u32, u32, u32);
extern u32 (*pm_tim_recover)(u32);
extern void cpu_wakeup_init(int), wd_32k_stop(void), load_calibration(void);
extern void clock_init(u32), gpio_init(int), random_generator_init(void);
extern void load_settings(void), init_io(void), reset_queues(void), run_cycle(void);
extern int read_image_crc(void);
extern int rand(void);
extern void start_reboot(void);

void fill_random(int n, u8 *dst)
{
    int i = 0;
    u32 value = 0;
    for (; i < n; i++) {
        if (!(i & 3))
            value = rand();
        dst[i] = value;
        value >>= 8;
    }
}

int main(void)
{
    sleep_hook = cpu_sleep_wakeup_32k_rc;
    pm_tim_recover = pm_tim_recover_32k_rc;
    blt_miscParam[2] = 1;
    cpu_wakeup_init(0);
    wd_32k_stop();
    load_calibration();
    clock_init(0xf20);
    gpio_init(1);
    config[0] = 0;
    config[2] = 3;
    config[1] = 1;
    config[9] = 0;
    config[CFG_MODE] = MODE_RADIO;
    config[CFG_FORGET_PEER] = 0;
    config[13] = 0;
    config[CFG_CHANNEL_STATS] = 0;
    config[CFG_PACKET_COUNTS] = 0;
    random_generator_init();
    read_image_crc();
    load_settings();
    unit_record = load_record(0x1a000, &unit_id, 4);
    init_io();
    reset_queues();
    watchdog_period = 146;
    TIMER2_TICK = 0;
    TIMER_CTRL = (TIMER_CTRL & 0xff8001ffu) | (146u << 9);
    TIMER_CTRL |= 0x40;
    TIMER_CTRL |= 0x800000;
    for (;;) {
        TIMER_STATUS = 8;
        run_cycle();
    }
}

void request_reboot(void)
{
    start_reboot();
}
