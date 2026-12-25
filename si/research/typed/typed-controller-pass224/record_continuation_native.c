#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
/* Diagnostic continuations. All records already allocated by fixture.
 * Return values identify scope exit, not production function results. */
unsigned native_record_payload(uint8_t *state,uint8_t *record,const uint8_t *p,uint8_t config){
 state[40]=10;state[77]=0;
 record[6]=p[2];record[7]=(record[7]&0xf0)|(p[3]&15);
 memcpy(record+8,p+4,6);memcpy(record+16,p+10,4);record[14]=p[14];record[15]=p[15];
 const unsigned type=p[9];
 if((type==38&&!(config&32))||((type==55||type==61)&&!(config&64))||(type==44&&!(config&32)))return 1;
 if(type==7&&p[6]!=6)return 2;
 return 0;
}
void native_record_defaults(uint8_t *record){
 record[6]=0;record[7]&=0xf0;record[8]=record[9]=0;
 record[10]=6;record[11]=record[12]=record[13]=record[14]=2;record[15]=0;
 record[16]=record[18]=30;record[17]=record[19]=0;
}
void native_record_alternate(uint8_t *state,uint8_t *record,unsigned reason,uint8_t config){
 unsigned extended=(config&32)&&(state[95]&32);
 record[6]=0;record[7]&=0xf0;record[8]=record[9]=0;
 record[10]=extended?12:6;record[11]=extended?4:2;record[12]=record[13]=extended?38:7;
 record[16]=record[18]=extended?60:30;record[17]=record[19]=0;record[14]=reason;record[15]=0;
}
unsigned native_record_copy_segment(uint8_t *state,const uint8_t *p){
 uint8_t *buffer=*(uint8_t **)(state+20);
 memcpy(buffer+p[1],p+3,14);
 return p[2]<=p[1]+14?2:1;
}
