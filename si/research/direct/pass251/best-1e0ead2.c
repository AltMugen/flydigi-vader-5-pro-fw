#include <stdint.h>
/* LLVM value v0: SDK debug name nibble */
/* LLVM value v7: SDK debug name nibble */
int8_t sdk_1e0ead2(uint32_t v0) {
    uint32_t v10;
    uint8_t v11;
    uint8_t v13;
    uint8_t v2;
    uint32_t v4;
    uint8_t v5;
    uint32_t v7;
    uint8_t v8;
    goto B1;
B1:
    v2 = (uint8_t)((int32_t)v0 < (int32_t)10);
    if (v2) {
    goto B3;
    } else {
    goto B6;
    }
B3:
    v4 = (uint32_t)((uint32_t)v0 + (uint32_t)48);
    v5 = (uint8_t)((uint32_t)v4);
    {
    uint8_t e0 = (uint8_t)(v5);
    v13=e0;
    }
    goto B12;
B6:
    v7 = (uint32_t)((uint32_t)v0 + (uint32_t)-10);
    v8 = (uint8_t)((int32_t)v7 < (int32_t)6);
    if (v8) {
    goto B9;
    } else {
    {
    uint8_t e0 = (uint8_t)(63);
    v13=e0;
    }
    goto B12;
    }
B9:
    v10 = (uint32_t)((uint32_t)v0 + (uint32_t)55);
    v11 = (uint8_t)((uint32_t)v10);
    {
    uint8_t e0 = (uint8_t)(v11);
    v13=e0;
    }
    goto B12;
B12:
    return (int8_t)(v13);
}
