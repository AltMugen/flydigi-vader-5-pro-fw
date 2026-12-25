/* Bounded source-only SHA context update, actual existing compression
 * provider. No credentials, packet transmission or production execution. */
#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern void native_sha_compress(void *);
typedef struct { uint32_t state[8],schedule[64],used,total_low,total_high; } ShaContext;
void native_sha_update(ShaContext *ctx,const uint8_t *data,unsigned length){
    while(length){unsigned n=64-ctx->used;if(n>length)n=length;memcpy((uint8_t*)ctx->schedule+ctx->used,data,n);ctx->used+=n;unsigned old=ctx->total_low;ctx->total_low+=n;ctx->total_high+=ctx->total_low<old;length-=n;data+=n;if(ctx->used==64){native_sha_compress(ctx);ctx->used=0;}}
}
extern const uint8_t sha_padding[64];
extern void native_sha_context_init(uint32_t *);
static inline __attribute__((always_inline)) uint32_t rev32(uint32_t x){return ((x&255)<<24)|((x&0xff00)<<8)|((x>>8)&0xff00)|(x>>24);}
void native_sha_final(ShaContext *ctx,uint8_t *digest){
    uint32_t low=ctx->total_low,high=ctx->total_high;
    unsigned n=(ctx->used<56?56:120)-ctx->used;native_sha_update(ctx,sha_padding,n);
    ctx->schedule[14]=rev32((high<<3)|(low>>29));ctx->schedule[15]=rev32(low<<3);native_sha_compress(ctx);
    for(unsigned i=0;i<8;i++)ctx->state[i]=rev32(ctx->state[i]);if(digest)memcpy(digest,ctx->state,32);
}
unsigned native_sha_digest(const uint8_t *data,unsigned length,uint8_t *out){
    ShaContext c;native_sha_context_init(c.state);native_sha_update(&c,data,length);native_sha_final(&c,out);return 1;
}
