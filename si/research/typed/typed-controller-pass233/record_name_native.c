#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern unsigned strlen(const char *);
extern const unsigned char *native_strchr(const unsigned char *,int);
extern void native_ascii_upper(uint8_t *,unsigned);
extern uint8_t *native_router_lookup(unsigned);
extern uint8_t record_keys[],header_record[];
static inline __attribute__((always_inline)) uint16_t le16(const uint8_t *p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
const uint8_t *native_path_segment(const uint8_t *name,uint8_t *out){
 if(*name=='/')++name;
 const uint8_t *end=native_strchr(name,'/');
 unsigned n=end?(unsigned)(end-name):strlen((const char *)name);
 unsigned size=n<15?n:15;memcpy(out,name,size);out[size]=0;native_ascii_upper(out,size);
 return name+n+(name[n]=='/');
}
/* Fixed-width, not a general glob: '*' skips corresponding positions until
 * a dot in the first string; '?' accepts the byte at its own position. */
int native_name_match(const uint8_t *name,const uint8_t *pattern){
 uint8_t a[17]={0},b[17]={0};memcpy(a,name,16);memcpy(b,pattern,16);native_ascii_upper(a,16);native_ascii_upper(b,16);
 unsigned star=0;
 for(unsigned i=0;i<16;++i){
  if(star){if(a[i]=='.')star=0;continue;}
  if(a[i]==b[i]){if(!a[i])break;continue;}
  if(b[i]=='?')continue;
  if(b[i]=='*'){star=1;continue;}
  return -1;
 }
 return 0;
}
unsigned native_record_key_copy(uint8_t *out,const uint8_t *in){
 uint8_t *p=native_router_lookup(le16(in)&0x0fff);if(!p)return 2;
 memcpy(out,p+34,5);return 0;
}
void native_record_key_pair(const uint8_t *in){*(uint16_t *)record_keys=le16(in);*(uint16_t *)(record_keys+2)=le16(in+2);}
void *native_header_record(const uint8_t *in){
 memcpy(header_record+16,in+4,8);const uint8_t *p=*(const uint8_t *const *)in;
 *(uint32_t *)(header_record+24)=*(const uint32_t *)(p+8);header_record[0]=p[13];
 *(uint16_t *)(header_record+28)=*(const uint16_t *)(in+12);
 /* Paired instruction stores the previous halfword while setting the next destination. */
 *(uint16_t *)(header_record+30)=*(const uint16_t *)(in+14);
 return memcpy(header_record+32,in+16,8);
}
unsigned native_buffer_read(const uint8_t *owner,uint8_t *out,unsigned length){
 if(!owner)return 0;uint8_t *p=*(uint8_t *const *)(owner+12);if(!p)return 0;
 uint32_t current=*(uint32_t *)p,limit=*(uint32_t *)(p+12);
 memcpy(out,*(uint8_t **)(p+8)+current,length);
 unsigned advance=limit-current; if(advance>length)advance=length;
 *(uint32_t *)p+=advance;return advance;
}
