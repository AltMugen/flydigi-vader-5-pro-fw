#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern int memcmp(const void *,const void *,unsigned);
extern uint8_t records[2][144],response_globals[];
unsigned native_read16(const uint8_t *p,unsigned offset){p+=offset;return (unsigned)p[0]+((unsigned)p[1]<<8);}
uint8_t *native_find_record(unsigned key){for(unsigned i=0;i<2;++i){uint16_t v=*(uint16_t *)(records[i]+88);if(v&&v==key)return records[i];}return 0;}
uint8_t *native_find_byte_record(unsigned key){for(unsigned i=0;i<2;++i){uint8_t *p=*(uint8_t **)(records[i]+124);if(p&&p[0]==key)return records[i];}return 0;}
uint8_t *native_find_memory_record(const uint8_t *key){for(unsigned i=0;i<2;++i){uint8_t *link=*(uint8_t **)(records[i]+116);if(*(uint16_t *)(records[i]+88)&&link&&(!key||!memcmp(link+187,key,6)))return records[i];}return 0;}
/* Intents are captured before an unknown external call. No actual send or
 * other external operation is implemented. Words: callback kind, opcode,
 * relative format, status, first arg, next arg and prepared local bytes. */
static unsigned intent(uint32_t *o,unsigned kind,unsigned opcode,unsigned fmt,unsigned status,unsigned a,unsigned b){o[0]=kind;o[1]=opcode;o[2]=fmt;o[3]=status;o[4]=a;o[5]=b;return 2;}
unsigned native_response_a(unsigned code,const uint8_t *p,uint32_t *o){
 switch(code){
 case 1025:case 1029:case 1033:case 1041:case 1043:case 1049:case 1055:return intent(o,1,15,148,0,1,code);
 case 1051:case 1052:return intent(o,1,15,148,native_find_record(native_read16(p,0)&4095)?0:2,1,code);
 case 1026:return intent(o,2,code,0,0,0,0);
 case 1035:case 1037:case 1067:case 1036:case 1038:case 1068:
  intent(o,2,code,28,0,(uintptr_t)p,0);o[6]=code;
  if(code==1035)memcpy(o+7,p+6,16);
  else if(code==1037){o[7]=p[6];memcpy(o+8,p+7,16);}
  else if(code==1067){o[7]=p[6];o[8]=p[7];o[9]=p[8];}
  return 2;
 case 1069:case 1070:case 1071:case 3168:return intent(o,3,code,0,0,(uintptr_t)p,0);
 default:return 0;
 }
}
unsigned native_response_b(unsigned code,const uint8_t *p,uint32_t *o){
 unsigned key;uint8_t *r;
 switch(code){
 case 2051:case 2052:if(!native_find_record(native_read16(p,0)))return 1;return intent(o,1,15,148,0,1,code);
 case 2055:return intent(o,1,15,148,0,1,code);
 case 2059:return native_find_memory_record(p)?intent(o,1,15,148,0,1,code):3;
 case 2057:case 2060:case 2061:
  key=native_read16(p,0)&4095;r=native_find_record(key);
  if(code==2061){if(r)r[45]=native_read16(p,2);return intent(o,2,code,37,r?0:12,key,0);}
  return intent(o,2,code,152,r?0:12,key,r?(code==2057?(((*(uint8_t **)(r+116))[39]>>3)&1):r[45]):0);
 case 2062:return intent(o,2,code,31,0,response_globals[1],0);
 case 2063:response_globals[1]=native_read16(p,0);return intent(o,2,code,0,0,0,0);
 case 2053:case 2054:case 2064:case 2065:return 1;
 default:return 0;
 }
}
