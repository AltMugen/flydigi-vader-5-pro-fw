/* Standalone bounded block arithmetic: SHA-256 compression and AES-128
 * word expansion, with standard constant tables independently identified.
 * No protocol, credentials, actual encryption or transport operation. */
#include <stdint.h>
extern const uint32_t sha_round[64];
extern const uint8_t aes_sbox[256];
extern const uint32_t aes_rcon[10];
static inline __attribute__((always_inline)) uint32_t rot(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static inline __attribute__((always_inline)) uint32_t rev(uint32_t x){return ((x&255)<<24)|((x&0xff00)<<8)|((x>>8)&0xff00)|(x>>24);}
typedef struct {uint32_t state[8],schedule[64];} ShaBlock;
void native_sha_compress(ShaBlock *block){
    uint32_t a=block->state[0],b=block->state[1],c=block->state[2],d=block->state[3],e=block->state[4],f=block->state[5],g=block->state[6],h=block->state[7];
    uint32_t *w=block->schedule;for(unsigned i=0;i<16;i++)w[i]=rev(w[i]);
    for(unsigned i=16;i<64;i++){uint32_t x=w[i-15],y=w[i-2];w[i]=w[i-16]+w[i-7]+(rot(x,7)^rot(x,18)^(x>>3))+(rot(y,17)^rot(y,19)^(y>>10));}
    for(unsigned i=0;i<64;i++){uint32_t t=h+(rot(e,6)^rot(e,11)^rot(e,25))+((e&f)^(~e&g))+sha_round[i]+w[i];uint32_t u=(rot(a,2)^rot(a,13)^rot(a,22))+((a&b)^(a&c)^(b&c));h=g;g=f;f=e;e=d+t;d=c;c=b;b=a;a=t+u;}
    block->state[0]+=a;block->state[1]+=b;block->state[2]+=c;block->state[3]+=d;block->state[4]+=e;block->state[5]+=f;block->state[6]+=g;block->state[7]+=h;
}
unsigned native_aes_word_expand(uint32_t *out,const uint8_t *input){
    if(!out||!input)return 0;
    for(unsigned i=0;i<4;i++){const uint8_t*p=input+4*i;out[i]=((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
    for(unsigned i=4;i<44;i++){uint32_t t=out[i-1];if(!(i&3))t=((uint32_t)aes_sbox[(t>>16)&255]<<24)|((uint32_t)aes_sbox[(t>>8)&255]<<16)|((uint32_t)aes_sbox[t&255]<<8)|aes_sbox[t>>24],t^=aes_rcon[i/4-1];out[i]=out[i-4]^t;}return 1;
}
