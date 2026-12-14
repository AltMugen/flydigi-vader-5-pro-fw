#ifndef F5_PLATFORM_H
#define F5_PLATFORM_H
#include "types.h"

#define SYSTEM_CLOCK_HZ 48000000u

typedef char check_tc32_abi
    [sizeof(u8) == 1 && sizeof(u16) == 2 && sizeof(u32) == 4 && sizeof(void *) == 4 ? 1 : -1];

#endif
