#ifndef F5_APP_H
#define F5_APP_H

#include "state.h"
#include "usb_device.h"

/* Radio test */
void single_tone(u8 level, signed char channel);

/* entry.c */
void begin_pairing(void);
void end_pairing(void);

/* radio.c */
void radio_power(void);
void radio_init(void);
void radio_irq(void);

/* channels.c */
u8 next_channel(u8 option, u8 index);
u8 status_byte(void);
void link_ack(const u8 *p);
void score_channels(void);
void drop_link(void);

/* link.c */
void init_link(void);
void service_tx(void);
void tx_timer(void);
void parse_response(void);

/* cycle.c */
void run_cycle(void);

/* Settings and pairing records */
void load_settings(void);
int save_receiver_id(void);
int clear_receiver_id(void);

/* host.c */
void select_direct(void);
void update_path(void);
void desktop_timer(void);
void set_usb_pullup(int on);
void track_output(const u8 *p, u32 len);
void expire_output(void);
int output_active(void);
void configure_uart(void);
void remember_output(const Report *p, u8 n);
void repeat_output(void);

/* endpoints.c */
void uart_reply(u8 size, const void *data);

/* input.c */
void reset_queues(void);
int parse_input(void);
int report_changed(const u8 *report, u8 n);
void uart_irq(void);

/* cache.c */
void select_report(void);
void decay(void);
void stage_ef(const Report *p);
void stage_xinput(const XReport *p);
void stage_ee(const Report *packet);
void request_reboot(void);
void clear_pending(void);
void forward_ef(void);

#endif
