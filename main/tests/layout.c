/* Field offsets and sizes for the tests, so that a test names a field
 * and no longer repeats a number that moves with the struct. This file is
 * compiled to assembly only; `make check` keeps the marked lines. */
#include "haptics/channels.h"
#include <stddef.h>

void layout(void);

#define OFFSET(type, field)                                                                        \
    __asm__("\n@layout " #type "." #field " %c0" : : "i"(offsetof(type, field)))
#define SIZE(type) __asm__("\n@layout " #type " %c0" : : "i"(sizeof(type)))

void layout(void)
{
    SIZE(TriggerChannel);
    OFFSET(HapticEngine, grip);
    OFFSET(HapticEngine, left);
    OFFSET(HapticEngine, paused);
    OFFSET(HapticEngine, pause_start);
}
