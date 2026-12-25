#include <stdint.h>
/* Bounded offset, valid pointer domain below fatal assertion. */
uint32_t native_ram_offset(const void *p){return (uintptr_t)p-61920u;}
void native_channel_record(uint8_t *entry,const uint8_t *config,unsigned alt){
 uint8_t *dst=*(uint8_t**)entry;unsigned lane=alt?1:0;unsigned size=config[14];uint16_t bits=*(const uint16_t*)(config+12);
 if(size)*(uint16_t*)(dst+18+2*lane)=(uint16_t)native_ram_offset(config+16);
 *(uint16_t*)(dst+22+2*lane)=(bits&15)|((bits>>2)&48);
 uint16_t *status=(uint16_t*)(dst+26+2*lane);
 *status=(size<<8)|(*status&4)|((bits>>6)&8)|((bits>>4)&3);
 if(entry[24]) *status=(*status&~16u)|((entry[16]&1u)<<4);
}
