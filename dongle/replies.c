#include "scheduler.h"
#include "reports.h"

/* Device and diagnostic responses sent to USB. */
Desktop desktop_held = {.mouse = 0};
u8 version_reply_needed = 0;
VersionReply version_buffer = {{0}};
u32 channel_report_tick = 0;
ReconnectState reconnect_state = RECONNECT_IDLE;
u8 desktop_idle_frames = 0;
volatile ReplyKind next_kind = REPLY_NONE;

static Command usb_reply_pool[COMMAND_SLOTS] = {{.length = 0}};
Queue usb_reply_queue = QUEUE_INIT(usb_reply_pool);
