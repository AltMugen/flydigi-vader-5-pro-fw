#ifndef F5_MAIN_MCU_H
#define F5_MAIN_MCU_H
#include <stddef.h>
#include "protocol.h"
#include "queue.h"

/* Reports from the main MCU and the commands queued for the receiver. */

/* UART DMA uses a 4-byte length followed by a 128-byte buffer. */
typedef struct _attribute_aligned_(4) {
    u32 n;
    u8 payload[128];
} UartReport;
STATIC_ASSERT(uart_dma_layout, sizeof(UartReport) == 132 && offsetof(UartReport, payload) == 4);

extern UartReport uart_rx_frame;
extern Queue radio_command_queue;
extern volatile u8 uart_revision;
extern u8 last_report_length;

void configure_uart(void);
void uart_irq(void);
void uart_reply(const u8 *report);
int uart_reply_ready(void);
void service_uart(void);
void service_gamepad(void);
void reset_gamepad_delivery(void);
int parse_input(void);
int report_changed(const u8 *report, u8 n);
void reset_queues(void);

#endif
