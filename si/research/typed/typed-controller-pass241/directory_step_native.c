#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern int native_name_match(const uint8_t *,const uint8_t *);
extern uint8_t directory_base[],directory_context[];
uint32_t native_directory_translate(uint32_t offset){return offset-*(uint32_t *)directory_base+*(uint32_t *)(directory_base+4);}
/* Checksum result supplied by preceding validated caller context; no
 * checksum peripheral, storage or real filesystem operation. */
int native_directory_step(uint8_t *out,const uint8_t *row,const uint8_t *pattern,unsigned checksum){
 if(checksum!=*(const uint16_t *)row)return 2;
 if(native_name_match(row+16,pattern)){return *(const uint16_t *)(row+14)?1:3;}
 memcpy(out+4,row,32);
 uint32_t v=*(uint32_t *)(out+8);
 *(uint32_t *)(out+8)=(out[16]&16)?native_directory_translate(v):v+*(uint32_t *)directory_context;
 return 0;
}
int native_directory_step_second(uint8_t *out,const uint8_t *row,const uint8_t *pattern,unsigned checksum){
 if(checksum!=*(const uint16_t *)row)return -251;
 if(native_name_match(row+16,pattern))return *(const uint16_t *)(row+14)?-255:3;
 memcpy(out,row,32);*(uint32_t *)(out+4)=*(uint32_t *)directory_context;return 0;
}
