#include <stdint.h>
extern uint8_t game[],metadata_config[];
extern const uint16_t timing_factors[];
extern void *memcpy(void *,const void *,unsigned);
static inline __attribute__((always_inline)) unsigned le16(const uint8_t *p){return (unsigned)p[0]+((unsigned)p[1]<<8);}
static inline __attribute__((always_inline)) void put16(uint8_t *p,unsigned v){p[0]=v;p[1]=v>>8;}
/* RAM-only diagnostic prefix, stopping at unqualified dispatch/callbacks. */
unsigned native_metadata_prefix(const uint8_t *p){
 unsigned kind=le16(p+6),code=p[8];
 if(game[88]==p[0]){
  game[216]=p[6];game[217]=p[7];game[93]=p[9];game[190]=p[12];game[191]=p[13];
  if(kind==1)return code<2||code>10?0:1;
  if(kind==le16(game+178)){
   game[196]=p[9];game[197]=p[10];return code==6||code==4||code==2?2:0;
  }
  if(kind==le16(game+186))return 3;
  if(kind!=le16(game+188))return 0;
  game[488]=1;if(code!=162)return 0;
  if(game[92]!=19)return 4;
  if(p[9]!=3||(game[312]&1))return 0;
  game[58]=p[13]*255u/100;game[59]=p[14]*255u/100;metadata_config[105]=game[58];metadata_config[106]=game[59];return 5;
 }
 game[204]=p[6];game[205]=p[7];game[194]=p[0];game[195]=p[1]&15;
 game[210]=p[6];game[211]=p[7];memcpy(game+212,p+9,4);
 if(kind==6)return code<1||code>9?0:6;
 if(kind==5)return code==18?7:0;
 return 8;
}
void native_timing_record_update(uint8_t *record,const uint8_t *q){
 unsigned old=le16(record+28),offset=le16(q+1),prior=le16(record+40);
 record[25]=q[0];put16(record+26,offset);put16(record+28,le16(q+3));put16(record+30,le16(q+5));put16(record+32,le16(q+7));
 unsigned factor=timing_factors[(record[39]>>5)&7]+500u;
 unsigned total=offset+old;
 /* paired store at 0x1e1b6a4 uses old r3, not new sum */
 unsigned first=(le16(q+3)*factor)*(le16(q+5)+1u);put16(record+40,(first/800u)*2u+2u);
 unsigned scaled=(factor*total/800u)*2u;unsigned cmp=(scaled+2u)&65535u;
 put16(record+42,prior>cmp?prior+65534u-scaled+2u*cmp:0);
}
void native_timing_tail(uint8_t *record,const uint8_t *q){memcpy(record+34,q,5);}
