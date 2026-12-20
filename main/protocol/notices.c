#include "protocol/notices.h"
#include "base/trace.h"
#include "protocol/command.h"
#include "protocol/transport.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { NOTICE_SLOTS = 8 };

/* Lines of text waiting to go to the host, oldest first. queue_notice() adds
 * one, or drops it when all the slots are taken; send_notice() sends one a pass. */
static struct {
    char messages[NOTICE_SLOTS][MAX_REPLY + 1];
    uint8_t read_index, write_index, count;
} notices;

void queue_notice(const char *format, ...)
{
    if (notices.count >= NOTICE_SLOTS)
        return;
    va_list args;
    va_start(args, format);
    (void)vsnprintf(notices.messages[notices.write_index], sizeof notices.messages[0], format,
                    args);
    va_end(args);
    notices.write_index = (notices.write_index + 1) % NOTICE_SLOTS;
    ++notices.count;
}

void send_notice(void)
{
    if (!notices.count)
        return;
    const char *message = notices.messages[notices.read_index];
    uint8_t frame[REPORT_SIZE] = {0};
    start_frame(frame, 0x21);
    frame[3] = 1;
    size_t length = strlen(message);
    if (length > MAX_REPLY)
        length = MAX_REPLY;
    memcpy(frame + 5, message, length);
    uint8_t sum = 0;
    const uint8_t *end = frame + REPORT_SIZE - 2;
    const uint8_t *p = frame + 1;
    do {
        sum += *++p;
    } while (p != end);
    frame[REPORT_SIZE - 1] = sum;
    post_frame(0, frame, 1);
    notices.read_index = (notices.read_index + 1) % NOTICE_SLOTS;
    --notices.count;
}
