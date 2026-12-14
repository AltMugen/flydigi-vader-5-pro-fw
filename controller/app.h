#ifndef F5_APP_H
#define F5_APP_H

#include "state.h"
#include "usb_device.h"

/* Radio test */
void single_tone(u8 level, signed char channel);

/* reports.c */
void select_report(void);

/* entry.c */
void begin_pairing(void);
void end_pairing(void);

/* radio.c */
void radio_power(void);
u8 next_channel(u8 unused, u8 channel);
void radio_init(void);
void configure_timing_b0(void);
void configure_timing_a4(void);
void advance_handshake(void);

/* hopping.c */
void drop_link(void);

/* link.c */
void score_channels(void);
void init_io(void);
void select_direct(void);
void update_path(void);
void service_tx(void);
void tx_timer(void);
void radio_irq(void);
void parse_response(void);

/* cycle.c */
void run_cycle(void);

/* storage.c */
int save_receiver_id(void);
int clear_receiver_id(void);

/* host.c */
void filter_axes(u16 *axis, int mode);
void desktop_timer(void);
void set_usb_pullup(int on);
void track_output(const u8 *p, u32 len);
void expire_output(void);
int output_active(const u8 *p, u32 len);
void configure_uart(void);
void remember_output(const Report *p, u8 n);
void repeat_output(void);

/* endpoints.c */
void uart_reply(u8 size, const void *data);
void reset_queues(void);

/* input.c */
int parse_input(void);
int report_changed(const u8 *report, u8 n);

/* cache.c */
void uart_irq(void);
void decay(void);
void stage_ef(const Report *p);
void stage_xinput(const XReport *p);
void stage_ee(const Report *packet);
void request_reboot(void);
void clear_pending(void);
u8 has_ef(void);
void clear_ef(void);
void forward_ef(void);

#endif
