/* Native EP0 class OUT processing; valid bounded initialized payload only.
 * Actual source is an already received RAM payload, never a bus read.
 * Context snapshot and fields are the independently recovered semantic model
 * mapped to decoded native offsets. No persistent configuration operation. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern void *stock_memcpy(void *,const void *,unsigned);
uint8_t *ep0_payload_copy_native(uint8_t *dest,unsigned n){
    const uint8_t *const *source=*(const uint8_t *const **)(stock_game+384);
    if(source)stock_memcpy(dest,*source,n);
    return dest;
}
unsigned ep0_out_native(const uint8_t *context,const uint8_t *setup){
    stock_memcpy(stock_game+920,context,24);
    uint8_t payload[64];
    unsigned n=setup[6]|((unsigned)setup[7]<<8);
    ep0_payload_copy_native(payload,n);
    unsigned value=setup[2]|((unsigned)setup[3]<<8);
    uint32_t *flags=(uint32_t *)(stock_game+328);
    switch(value){
    case 0x0313:
        for(unsigned i=0;i<6;++i)stock_game[631-i]=payload[i+1];
        for(unsigned i=0;i<16;++i)stock_game[772+i]=payload[7+i];
        stock_game[156]=0x55;break;
    case 0x0201:
        if(!payload[0]){stock_game[59]=payload[2]?0xff:0;stock_game[58]=payload[4]>=64?payload[4]:0;}break;
    case 0x03f5:
        for(unsigned i=0;i<6;++i)stock_game[626+i]=payload[2+i];
        if(stock_game[626]==0x55&&stock_game[627]==0xaa){*flags|=1;stock_game[324]=0;}break;
    case 0x03f4:
        if(payload[1]==11)*flags&=~(1u<<11);else *flags|=1u<<11;break;
    default:break;
    }
    return 0;
}
