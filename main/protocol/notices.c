#include "log.h"
#include "transport.h"
#include "command.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char messages[8][27];
static uint8_t read_index, write_index, count;

void queue_notice(const char *format, ...)
{
    if (count >= 8)
        return;
    va_list args;
    va_start(args, format);
    (void)vsnprintf(messages[write_index], sizeof messages[0], format, args);
    va_end(args);
    write_index = (write_index + 1) % 8;
    ++count;
}

void send_notice(void)
{
    if (!count)
        return;
    const char *message = messages[read_index];
    uint8_t frame[REPORT_SIZE] = {0};
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = 0x21;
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
    read_index = (read_index + 1) % 8;
    --count;
}
