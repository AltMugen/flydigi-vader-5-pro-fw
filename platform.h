#ifndef F5_PLATFORM_H
#define F5_PLATFORM_H
#include "tc32_constants.h"

/* ABI of the TC32 compiler used for this image. The layout also depends on
 * -fpack-struct. Make host-size mistakes fail at compile time. */
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned int u32;
typedef char check_tc32_abi
    [sizeof(u8) == 1 && sizeof(u16) == 2 && sizeof(u32) == 4 && sizeof(void *) == 4 ? 1 : -1];

/* Each recovered routine has its own linker input section. */
#define FN(name)       __attribute__((noinline, section(".text." #name)))
#define REG8(address)  (*(volatile u8 *)(address))
#define REG16(address) (*(volatile u16 *)(address))
#define REG32(address) (*(volatile u32 *)(address))

#endif
