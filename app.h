#ifndef F5_APP_H
#define F5_APP_H

#include "state.h"

extern u8 band_mode, last_ef, default_input_mode, axis_mode, previous_mode;
extern u8 channels[12] __attribute__((aligned(4))), scan_data[16] __attribute__((aligned(4)));
extern const u8 hopping[10] __attribute__((aligned(4))), scan[15] __attribute__((aligned(4)));
extern u32 defaults[19];
extern volatile u32 rx_wait;
extern Queue queue0, queue1;
extern u32 image_crc_state;
extern const u32 crc4[16];

/* Radio test */
void single_tone(u8 level, signed char channel);

/* control.c */
void route_report(u8 *p, u32 len);
void store_callback(UsbCallback value);
void poll_usb(void);
void init_usb_fifo(void);

/* queue.c */
void queue_reset(Queue *q);

/* reports.c */
void select_report(void);

/* entry.c */
void begin_pairing(void);
void end_pairing(void);
u32 crc16(const u8 *p, int n);

/* update.c */
int read_image_crc(void);
void reset_usb_queue(void);
void usb_callback(u8 active, u32 unused, u16 value);
void service_vendor(void);

/* radio.c */
void radio_power(void);
u8 next_channel(u8 unused, u8 channel);
void radio_init(void);
void configure_timing_b0(void);
void configure_timing_a4(void);
void setup_usb(void);
void drop_link(void);
void advance_handshake(void);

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
void read_mode(u8 *a, u8 *b);
u8 set_test_mode(u8 command, u8 a, u8 b);
void run_cycle(void);

/* storage.c */
int save_unit(void);
int clear_unit(void);

/* host.c */
void filter_axes(u16 *axis, int mode);
void other_timer(void);
void set_analog_flag(int on);
void track_output(const u8 *p, u32 len);
void expire_output(void);
int output_active(const u8 *p, u32 len);
void configure_uart(void);
void remember_output(const u8 *p, u8 n);
void repeat_output(void);

typedef struct {
    u8 type, flags;
    u16 mask, buttons;
    u8 lt, rt;
    u16 lx, ly, rx, ry;
    u8 extra;
    u16 extra_x, extra_y;
    u8 values[4], other;
    u16 ext;
} ReportFields;

typedef struct {
    u8 header[3];
    ReportFields data;
    u8 checksum;
} Report;

typedef char check_layout[sizeof(Report) == 32 ? 1 : -1];

/* desktop.c */
void clear_extra(ReportFields *p, u8 *last);

/* endpoints.c */
void uart_reply(u8 size, const void *data);
u8 byte_sum(const u8 *p, unsigned n);
void reset_queues(void);

/* input.c */
int parse_input(void);
int report_changed(const u8 *report, u8 n);
void handle_output(const u8 *src, u32 len);

/* cache.c */
void uart_irq(void);
int usb_ep1(const u8 *src, u8 n);
void decay(void);
void stage_ef(const u8 *p);
void stage20(const u8 *p);
void stage_ee(const u8 *src);
void request_reboot(void);
void init_input_state(void);
void clear_pending(void);
u8 has_ef(void);
void clear_ef(void);
void forward_ef(void);

/* calibration.c */
int load_adc_trim(u32 addr);
void load_calibration(void);
u32 crc32_half_cal(u32 state, const u8 *p, const u32 *lookup, int n);

#endif
