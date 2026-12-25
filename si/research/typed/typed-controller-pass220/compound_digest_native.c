/* Standalone bounded HMAC-SHA256 arithmetic over synthetic test buffers.
 * Actual static descriptor's four digest providers are independently tested.
 * No credential, pairing, protocol or transport interface. */
#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern void *memset(void *,int,unsigned);
extern void native_sha_context_init(uint32_t *);
extern void native_sha_update(void *,const uint8_t *,unsigned);
extern void native_sha_final(void *,uint8_t *);
extern unsigned native_sha_digest(const uint8_t *,unsigned,uint8_t *);
void native_compound_digest(const uint8_t *key,unsigned keylen,const uint8_t *data,unsigned len,uint8_t *result){
    uint32_t ctx[75];uint8_t block[64],inner[32];
    if(keylen>64){native_sha_digest(key,keylen,block);memset(block+32,0,32);}else{memcpy(block,key,keylen);memset(block+keylen,0,64-keylen);}
    for(unsigned i=0;i<64;i++)block[i]^=0x36;
    native_sha_context_init(ctx);native_sha_update(ctx,block,64);native_sha_update(ctx,data,len);native_sha_final(ctx,inner);
    for(unsigned i=0;i<64;i++)block[i]^=0x6a;
    native_sha_context_init(ctx);native_sha_update(ctx,block,64);native_sha_update(ctx,inner,32);native_sha_final(ctx,inner);
    if(result)memcpy(result,inner,32);
}
