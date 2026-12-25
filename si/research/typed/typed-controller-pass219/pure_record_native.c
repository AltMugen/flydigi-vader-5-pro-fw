/* Standalone polynomial remainder, four-byte GF transform and RAM record
 * construction. No actual radio or protocol session. */
#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint8_t access_settings[];
extern uint8_t queue_index[];
extern uint8_t queue_records[];
unsigned native_gf_double(unsigned x){uint8_t v=(uint8_t)x;return (uint8_t)((v<<1)^((v&128)?0x1b:0));}
void native_mix_column(uint8_t *out,const uint8_t *in){
    /* Original reads each byte again; qualifier requires nonoverlap. */
    for(unsigned i=0;i<4;i++){out[i]=(uint8_t)(native_gf_double(in[i])^native_gf_double(in[(i+1)&3])^in[(i+1)&3]^in[(i+2)&3]^in[(i+3)&3]);}
}
void native_polynomial34(uint8_t field[5],const uint8_t input[6]){
    uint32_t low=(uint32_t)input[0]|((uint32_t)input[1]<<8)|((uint32_t)input[2]<<16);
    uint64_t word=(uint64_t)(low|((low&0x800000)?0x13000000u:0x2c000000u))<<34;
    word^=(uint64_t)2206502292u<<32;
    const uint64_t poly=((uint64_t)5<<32)|2238791081u;
    for(int bit=63;bit>=34;--bit)if(word&((uint64_t)1<<bit))word^=poly<<(bit-34);
    word^=((uint64_t)2<<32)|3150730492u;
    for(unsigned i=0;i<5;i++)field[i]=(uint8_t)(word>>(8*i));
}
void native_sync_record(const uint8_t input[6],unsigned value,unsigned mode,uint8_t out[18]){
    native_polynomial34(out,input);
    out[4]=(out[4]&3)|(input[0]<<2);out[5]=(input[0]>>6)|(input[1]<<2);out[6]=(input[1]>>6)|(input[2]<<2);
    out[7]=(uint8_t)((input[2]>>6)|(access_settings[97]<<2)|(access_settings[96]<<4)|128);
    out[8]=input[3];out[9]=input[4];out[10]=input[5];out[11]=(uint8_t)value;out[12]=(uint8_t)(value>>8);out[13]=(uint8_t)(value>>16);out[14]=(uint8_t)(mode&7);out[15]=out[16]=out[17]=0;
}
unsigned native_queue_record_read(unsigned ignored,uint8_t *out){
    (void)ignored;uint8_t *r=queue_records+36u*queue_index[0];uint32_t v=*(uint32_t*)r;if(!(v&1))return 0;
    unsigned n=(v>>7)&255;out[0]=(uint8_t)((v>>3)&15);out[1]=(uint8_t)((v>>2)&1);out[2]=0;out[3]=0;memcpy(out+4,r+4,n);*(uint32_t*)r=v|2;return n+4;
}
