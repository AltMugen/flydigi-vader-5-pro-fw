#include <stdint.h>
/* Diagnostic planning only. No callback or protocol operation executed. */
unsigned native_event_route(const uint8_t *p,uint32_t *intent){
 uint32_t type=*(const uint32_t*)p;
 switch(type){
 case 1025:intent[0]=(uintptr_t)(p+4);intent[1]=*(const uint32_t*)(p+8)*1280u;intent[2]=p[12];return 1;
 case 1026:return 2;
 case 1029:intent[0]=0;intent[1]=(uintptr_t)(p+4);intent[2]=p[20];intent[3]=*(const uint32_t*)(p+16);return 3;
 case 1049:case 3326:for(unsigned i=0;i<6;i++)((uint8_t*)intent)[i]=p[4+i];if(type==1049){intent[2]=p[12];return 4;}return 5;
 case 3325:return 6;
 case 3098:intent[0]=p[4];return 7;
 default:return 0;
 }
}
