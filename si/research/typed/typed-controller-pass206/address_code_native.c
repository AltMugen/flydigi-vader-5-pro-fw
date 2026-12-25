/* Pure address-derived polynomial checkword, returns five bytes in RAM.
 * This module neither programs a radio nor establishes a connection. */
#include <stdint.h>
void address_checkword(unsigned char out[5],const unsigned char address[6]){
    uint32_t lap=((uint32_t)address[2]<<16)|((uint32_t)address[1]<<8)|address[0];
    uint32_t word=lap|((lap&0x800000)?0x13000000:0x2c000000);
    uint64_t remainder=((uint64_t)word<<34)^UINT64_C(0x83848d9400000000);
    const uint64_t generator=UINT64_C(0x585713da9);
    for(int bit=63;bit>=34;--bit)
        if((remainder>>bit)&1)remainder^=generator<<(bit-34);
    remainder^=UINT64_C(0x2bbcc54fc);
    for(unsigned i=0;i<5;++i){out[i]=(uint8_t)remainder;remainder>>=8;}
}
