/* Pure typed record construction; no radio or packet submission. */
#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint8_t game[];
static inline __attribute__((always_inline)) uint16_t get16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static inline __attribute__((always_inline)) void put16(uint8_t *p,uint16_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
void native_link_record_build(const uint8_t *record,uint8_t *out,unsigned type,unsigned n,const uint8_t *extra){
    if(type==0||type==2||type==6){uint16_t flags=(get16(out+12)&0xffc0)|(uint16_t)type;out[14]=(uint8_t)(n+6);flags=(flags&0xff8f)|((record[360]&1u)<<6);put16(out+12,flags);memcpy(out+16,record+361,6);memcpy(out+22,extra,n);}
    else if(type==1){uint16_t flags=(get16(out+12)&0xffc0)|1;out[14]=12;flags=(flags&0xff81)|((record[360]&1u)<<6);put16(out+12,flags);memcpy(out+16,record+361,6);flags=(get16(out+12)&~0x80u)|((record[367]&1u)<<7);put16(out+12,flags);memcpy(out+22,record+368,6);}
}
void native_controller_status_build(uint8_t *out,const uint8_t id[4],unsigned a,unsigned b,unsigned c){
    out[0]=172;out[1]=192;memcpy(out+2,id,4);out[6]=255;out[7]=255;out[8]=(uint8_t)a;out[9]=0;out[10]=(game[131]!=0);out[11]=1;out[12]=game[3026];out[13]=130;out[14]=105;out[15]=0;out[16]=(uint8_t)b;out[17]=(uint8_t)c;out[18]=253;out[19]=16;
}
