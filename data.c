/* Initialized data, separated from the reconstructed functions.
 * The names of undocumented fields are descriptive only. */
#include "platform.h"
#include "packet.h"
#include "rf_layout.h"
#include "protocol.h"
#define HOPS 5, 28, 56, 40, 8, 32, 75, 12, 36, 68
#define SCAN 28, 56, 8, 32, 64, 12, 36, 68, 16, 44, 72, 20, 48, 24, 52
const u8 hopping[10] = {HOPS};
const u8 scan[15] = {SCAN};
const u8 masks[4] = {2, 4, 8, 16};
const u8 diff_masks[4] = {2, 4, 8, 16};
u8 channels[12] = {HOPS};
u8 scan_data[16] = {SCAN};
PairPacket pairing = {.fields = {11, 10, 1, {.raw = 0x0c0c0c0c}, 0x0c0c0c0c}};
Packet tx = {36, 35, 2, {0}};
extern u8 queue0_storage[], queue1_storage[], command_storage[];
Queue queue0 = {80, 4, 0, 0, queue0_storage};
Queue queue1 = {8, 8, 0, 0, queue1_storage};
extern u8 reply_storage[];
/* Preserve the stock slot count even though the index uses a bit mask. */
Queue reply_queue = {39, 12, 0, 0, reply_storage};
Queue command_queue = {39, 12, 0, 0, command_storage};
volatile u32 rx_wait = 350;
u8 last_ef = 1;
ReportBuffer report_buffer = {.bytes = {0, SYNC_FIRST, SYNC_SECOND, CMD_INPUT}};
u32 defaults[19] = {0, 0x01020304, 8, 14, 13};
u8 *link_params = (u8 *)defaults + 17;
u8 band_mode = 0xff;
u8 previous_mode = MODE_RADIO;
u8 desktop_active = PATH_STARTUP;
u8 axis_mode = 2;
u8 enabled = 1;
u32 image_crc_state = ~0u;
/* Reflected CRC-32 nibble lookup table for crc32_half_cal. */
#define STEP(x)   (((x) >> 1) ^ (((x) & 1u) ? 0xedb88320u : 0u))
#define NIBBLE(x) STEP(STEP(STEP(STEP(x))))
const u32 crc4[16] = {NIBBLE(0),  NIBBLE(1),  NIBBLE(2),  NIBBLE(3), NIBBLE(4),  NIBBLE(5),
                      NIBBLE(6),  NIBBLE(7),  NIBBLE(8),  NIBBLE(9), NIBBLE(10), NIBBLE(11),
                      NIBBLE(12), NIBBLE(13), NIBBLE(14), NIBBLE(15)};
/* Magnitude mask and saturation threshold used for each stick axis. */
const AxisMode axis_modes[6] = {{0xffc0, 0x7fc0}, {0xff00, 0x7f00}, {0xffc0, 0x7fc0},
                                {0xfff0, 0x7fd0}, {0xff80, 0x7f80}, {0xffe0, 0x7fc0}};
