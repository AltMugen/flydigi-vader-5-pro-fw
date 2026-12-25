/* Read-only cached report payload with stock RAM shadow flag update. */
#include <stdint.h>
extern uint8_t game[];
extern void *memcpy(void *,const void *,unsigned);
extern void local_irq_disable_native(void),local_irq_enable_native(void);
unsigned native_queue_cache_read(unsigned ignored,uint8_t *out){
    (void)ignored;local_irq_disable_native();unsigned flags=game[84],idx=flags&1u,n=game[174+idx];if(n){game[84]=(uint8_t)(flags|2);out[0]=game[83];memcpy(out+1,game+1216+16*idx,n);}local_irq_enable_native();n=game[174+idx];return n?n+1:0;
}
