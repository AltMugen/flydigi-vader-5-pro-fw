#include <stdint.h>
extern void *memcpy(void*,const void*,unsigned);
extern unsigned native_command_le16(const uint8_t*,unsigned);
static inline __attribute__((always_inline)) void half(uint8_t*p,unsigned i,unsigned v){*(uint16_t*)(p+i)=v;}
static inline __attribute__((always_inline)) unsigned rd(const uint8_t*p,unsigned i){return *(const uint16_t*)(p+i);}
/* Synthetic record continuations, external callbacks and data acquisition not performed. */
unsigned native_record_copy_fields(uint8_t*p,const uint8_t*src){if(p[53]!=1)return 0;memcpy(p+148,src+36,8);memcpy(p+164,src+44,4);return p[53]==1;}
void native_record_four_halves(uint8_t*p,const uint8_t*src){half(p,6,native_command_le16(src,0));half(p,18,native_command_le16(src,2));half(p,4,native_command_le16(src,4));half(p,16,native_command_le16(src,6));}
void native_record_four_halves_alt(uint8_t*p,const uint8_t*src){native_record_four_halves(p,src);}
void native_record_copy_eight(uint8_t*p,const uint8_t*src){memcpy(p+21,src,8);}
void native_record_copy_eight_alt(uint8_t*p,const uint8_t*src){memcpy(p+21,src,8);}
unsigned native_record_set_properties(uint8_t*p,const uint8_t*src,const uint8_t*owner){p[29]=src[2];half(p,30,native_command_le16(src+2,1));half(p,32,native_command_le16(src+2,3));return *(const uint32_t*)(owner+64+8u*owner[104])!=0;}
