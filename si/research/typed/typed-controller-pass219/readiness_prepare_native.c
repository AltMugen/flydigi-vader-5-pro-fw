/* Diagnostic-only scope of readiness state worker. When return==1, the
 * original proceeds to an unexecuted callback while IRQ scope is active.
 * This function is NOT a production entry point and must not be used on hardware. */
#include <stdint.h>
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern uint8_t link_head[],task_head[],game[];
extern const uint8_t readiness_descriptor[];
unsigned native_readiness_prepare(void){
    local_irq_disable_native();
    for(uint8_t *p=*(uint8_t**)link_head;p!=link_head;p=*(uint8_t**)p){if(*(uint32_t*)(p+228)&&!(p[43]&2)){local_irq_enable_native();return 0;}}
    unsigned flags=0;for(uint8_t *p=*(uint8_t**)task_head;p!=task_head;p=*(uint8_t**)p)flags|=*(uint16_t*)(p-10);
    local_irq_enable_native();if(flags&0xff18)return 0;
    local_irq_disable_native();for(uint8_t *p=*(uint8_t**)task_head;p!=task_head;p=*(uint8_t**)p)if(p[-10]&16){local_irq_enable_native();return 0;}
    uint8_t *p=game+1184;if(p[0]){local_irq_enable_native();return 0;}
    p[0]=1;*(uint16_t*)(p+10)=1;*(uint16_t*)(p+12)=336;p[7]=1;p[8]=0;*(uintptr_t*)(p+28)=(uintptr_t)readiness_descriptor;p[4]=1;return 1;
}
