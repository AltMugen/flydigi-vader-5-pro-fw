#ifndef F5_TC32_CONSTANTS_H
#define F5_TC32_CONSTANTS_H

/* Shared by the C code and the preprocessed TC32 .S files.
 * Only use expressions understood by both GCC and the assembler. */
#define SYSTEM_TICK_ADDR        0x800740
#define GPIO_B_IN_ADDR          0x800508
#define USB_HOST_CONNECTED_ADDR 0x80010b
#define IRQ_SOURCE_ADDR         0x800648
#define USB_MDEV_ADDR           0x80010a
#define TIMER_CTRL_ADDR         0x800620

#define PAIRED_RX_WAIT       550
#define RECORD_COMPACT_AFTER 3000
#define UPDATE_BEGIN         0xff01
#define UPDATE_END           0xff02
#define UPDATE_TIMER_BIT     0x800000
#define IMAGE_MARKER         0x544c4e4b
#define IMAGE_SLOT_SIZE      0x10000
#define IMAGE_MARKER_OFFSET  8

/* Stock timer runs at 16 MHz. Preserve unsigned arithmetic in C. */
#ifdef __ASSEMBLER__
#define TICKS_US(n) ((n) * 16)
#define TICKS_MS(n) ((n) * 16000)
#else
#define TICKS_US(n) ((n) * 16u)
#define TICKS_MS(n) ((n) * 16000u)
#endif

#endif
