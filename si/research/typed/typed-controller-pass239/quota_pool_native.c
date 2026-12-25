#include <stdint.h>
extern void *memset(void *,int,unsigned);
extern void *pool_alloc(void *,uint32_t);
extern void pool_free(void *);
extern uint16_t block_size(const void *);
extern uint8_t pool_base[],quota_table[];
/* Valid-block guard; invalid paths deliberately return to diagnostic caller,
 * not original error/diagnostic callback. */
unsigned native_block_guard_scope(const uint8_t *p){
 if(!p)return 1;
 const uint8_t *h=p-28,*pool=h-*(const uint16_t *)(p-14);
 return *(const uint32_t *)h==0x12345678&&*(const uint32_t *)(p-8)==0x23456789&&*(const uint32_t *)pool==0x87654321&&*(const uint32_t *)(pool+40)==0x98765432;
}
void *native_quota_allocate(unsigned kind,unsigned payload){
 uint8_t *q=quota_table+kind*4;
 unsigned limit=q[0];if(limit&&*(int16_t *)(q+2)>=(int32_t)(limit*12288u/100))return 0;
 uint8_t *p=pool_alloc(pool_base,payload+32);if(!p)return 0;memset(p,0,32);p[15]=(uint8_t)kind;
 *(uint16_t *)(q+2)+=block_size(p);return p;
}
void native_quota_free(uint8_t *p){
 unsigned kind=p[15];if(!native_block_guard_scope(p))return;
 uint16_t *value=(uint16_t *)(quota_table+4*kind+2);uint16_t remain=*value-block_size(p);
 *value=(int16_t)remain<=0?0:remain;pool_free(p);
}
