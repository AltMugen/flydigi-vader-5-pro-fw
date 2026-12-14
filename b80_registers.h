#ifndef F5_B80_REGISTERS_H
#define F5_B80_REGISTERS_H

#include "register.h"

/* F5 radio accesses without a matching name in the B80 1.5.0 register header. */
#define RF_ACCESS_CODE REG_ADDR32(0x408)
#define RF_ACCESS_BYTE REG_ADDR8(0x40c)
#define RF_START_TICK  REG_ADDR32(0xf18)
#define RF_WAIT_TICKS  REG_ADDR32(0xf28)

#endif
