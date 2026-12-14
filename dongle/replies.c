/* Device and diagnostic responses sent to USB. */
#include "receiver.h"
#include "scheduler.h"

Desktop desktop_held = {.mouse = 0};
u8 version_reply_needed = 0;
VersionReply version_buffer = {{0}};
u32 channel_report_tick = 0;
u8 reconnect_state = 0, desktop_idle_frames = 0;
volatile u8 next_kind = REPLY_NONE;

static Command usb_reply_pool[COMMAND_SLOTS] = {{.length = 0}};
Queue usb_reply_queue = QUEUE_INIT(usb_reply_pool);
