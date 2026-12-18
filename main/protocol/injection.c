#include "diagnostics.h"
#include <stddef.h>

typedef struct {
    uint8_t id;
    Injection *run;
} InjectionGroup;

Injection inject_patch;
Injection inject_stick;
Injection inject_calibration;
Injection inject_mapping;
Injection inject_haptics;
Injection inject_power;
Injection inject_pairing;
Injection inject_event;
Injection inject_status;
Injection inject_mode;

static const InjectionGroup injections[] = {
    {0x01, inject_patch},
    {0x02, inject_stick},
    {0x03, inject_calibration},
    {0x04, inject_mapping},
    {0x07, inject_haptics},
    {0x0b, inject_power},
    {0x0e, inject_pairing},
    {0x08, inject_event},
    {0x09, inject_status},
    {0x10, inject_mode},
    {0, NULL},
};

uint8_t inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size,
               uint8_t *out, uint8_t capacity, uint8_t *written)
{
    if (!written)
        return 0xfd;
    *written = 0;
    for (unsigned i = 0; injections[i].run; i++) {
        if (injections[i].id == group)
            return injections[i].run(op, data, size, out, capacity, written);
    }
    return 0xfe;
}
