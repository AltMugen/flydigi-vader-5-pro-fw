#ifndef F5_PLATFORM_H
#define F5_PLATFORM_H
#include "compiler.h"
#include "types.h"

#if defined(F5_CONTROLLER) == defined(F5_DONGLE)
#error "Select exactly one firmware target"
#endif

#define SYSTEM_CLOCK_HZ 48000000u

/* The TC32 C99 compiler predates _Static_assert. */
#define STATIC_ASSERT(name, condition) typedef char check_##name[(condition) ? 1 : -1]

STATIC_ASSERT(tc32_abi,
              sizeof(u8) == 1 && sizeof(u16) == 2 && sizeof(u32) == 4 && sizeof(void *) == 4);

#endif
