/* Field offsets and sizes for the tests, so that a test names a field
 * and no longer repeats a number that moves with the struct. This file is
 * compiled to assembly only; `make check` keeps the marked lines. */
#include <stddef.h>

#define OFFSET(type, field)                                                                        \
    __asm__("\n@layout " #type "." #field " %c0" : : "i"(offsetof(type, field)))
#define SIZE(type) __asm__("\n@layout " #type " %c0" : : "i"(sizeof(type)))

#include "layout/curves.h"
#include "layout/haptics.h"
#include "layout/input.h"
#include "layout/mapping.h"
#include "layout/storage.h"
#include "layout/system.h"
#include "layout/usb.h"

void layout(void);

void layout(void)
{
    layout_curves();
    layout_haptics();
    layout_input();
    layout_mapping();
    layout_storage();
    layout_system();
    layout_usb();
}
