/* Standalone arithmetic block transform with initialized synthetic input and
 * round words; no credential processing, pairing or hardware interface. */
#include <stdint.h>
extern const uint8_t aes_sbox[256];
extern void *memcpy(void *,const void *,unsigned);
extern void native_mix_column(uint8_t *,const uint8_t *);
void native_copy16(uint8_t *out,const uint8_t *in){memcpy(out,in,16);}
void native_round_xor(uint8_t *p,const uint8_t *round){for(unsigned c=0;c<4;c++)for(unsigned i=0;i<4;i++)p[4*c+i]^=round[4*c+3-i];}
unsigned native_aes_block(uint8_t *out,const uint8_t *in,const uint8_t *schedule){
    if(!out||!in||!schedule)return 0;uint8_t state[16],tmp[16];native_copy16(state,in);native_round_xor(state,schedule);
    for(unsigned r=1;r<=10;r++){
        for(unsigned c=0;c<4;c++)for(unsigned j=0;j<4;j++)tmp[4*c+j]=aes_sbox[state[4*((c+j)&3)+j]];
        if(r<10){for(unsigned c=0;c<4;c++)native_mix_column(state+4*c,tmp+4*c);}else native_copy16(state,tmp);
        native_round_xor(state,schedule+16*r);
    }
    native_copy16(out,state);return 1;
}
