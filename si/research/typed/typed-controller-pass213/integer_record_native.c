/* Generic multiword integer/byte record operations. No cryptographic
 * protocol, pairing, keys, hardware, or actual persistent operations. */
#include <stdint.h>
typedef struct {
    uint32_t reserved0;
    int16_t used;
    uint16_t reserved6;
    uint32_t reserved8;
    uint32_t *words;
} word_record;
static word_record *trim(word_record *r){
    while(r->used>=2&&r->words[r->used-1]==0)--r->used;
    return r;
}
word_record *native_record_right_shift(word_record *r,int shift){
    if(shift<1)return 0;
    uint32_t *p=r->words;unsigned whole=((unsigned)shift-1)/32,bit=(unsigned)shift-32*whole; /* stock residual 1..32 */
    int used=r->used;
    if(whole>=(unsigned)used){p[0]=0;used=1;}
    else if(whole){used-=whole;for(int i=0;i<used;++i)p[i]=p[i+whole];}
    r->used=(int16_t)used;
    if(bit){
        uint32_t carry=0,mask=bit==32?UINT32_MAX:(UINT32_C(1)<<bit)-1;
        for(int i=used-1;i>=0;--i){uint32_t x=p[i];p[i]=(bit==32?0:x>>bit)|(carry<<(32-bit));carry=x&mask;}
    }
    return trim(r);
}
void native_record_export_destructive(int count,uint32_t *words,uint8_t *out){
    count=(int16_t)count;
    for(int i=count;i>0;--i){
        uint32_t x=words[i-1];
        out[0]=(uint8_t)(x>>24);out[1]=(uint8_t)(x>>16);out[2]=(uint8_t)(x>>8);out[3]=(uint8_t)x;
        words[i-1]=0;out+=4;
    }
}
void native_record_unpack6(uint32_t *words,const uint8_t bytes[24]){
    for(unsigned i=0;i<6;++i){
        const uint8_t *p=bytes+20-4*i;
        words[i]=((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
    }
}
