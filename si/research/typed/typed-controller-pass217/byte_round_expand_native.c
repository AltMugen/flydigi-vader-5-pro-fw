/* Standalone 17x16 byte-round expansion arithmetic. Standard reversed
 * bias rows validated independently against the double exponent formula. */
#include <stdint.h>
extern const uint8_t round_bias[16][16];
void native_byte_round_expand(const uint8_t input[16],uint8_t out[272]){
    uint8_t state[17];state[16]=0;
    for(unsigned i=0;i<16;i++){state[i]=input[i];state[16]^=input[i];}
    for(unsigned i=0;i<16;i++)out[i]=state[i];
    for(unsigned round=0;round<16;round++){
        for(unsigned i=0;i<17;i++)state[i]=(uint8_t)((state[i]<<3)|(state[i]>>5));
        unsigned offset=round+1;
        for(unsigned i=0;i<16;i++){out[(round+1)*16+i]=(uint8_t)(state[offset]+round_bias[round][15-i]);if(++offset==17)offset=0;}
    }
}
