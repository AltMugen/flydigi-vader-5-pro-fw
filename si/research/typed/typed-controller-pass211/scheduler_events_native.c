/* Typed, bounded state transitions in existing scheduler frame. All external
 * commands, posts and delay requests are explicit diagnostic intents only. */
#include <stdint.h>
extern volatile unsigned char game[];
extern const unsigned char descriptors[];
extern void capture_delay_intent(unsigned);
extern void capture_post_intent(const void*,unsigned,unsigned,unsigned);
extern void capture_command_intent(const void*,...);
#define U8(off) (game[(off)])
#define U16(off) (*(volatile uint16_t*)(game+(off)))
#define U32(off) (*(volatile uint32_t*)(game+(off)))
static void post(unsigned code){capture_post_intent(descriptors+696,0x400000u+code,0,0);}
unsigned native_scheduler_timeout_command(void){
    capture_command_intent(descriptors+152,0u);U8(97)=17;
    if(U32(360)&65536u)return 0;
    U32(328)&=~0x80000u;return 1;
}
unsigned native_scheduler_clear_mode_flags(void){
    U32(332)&=~0x40000u;U32(332)&=~0x80000u;
    capture_delay_intent(2);U32(500)=7;post(10);return 0;
}
unsigned native_scheduler_delay_policy(void){
    unsigned mode=U8(47);
    if(mode<2)return 0;
    unsigned delay=mode>=4?5:mode==3?4:3;
    capture_delay_intent(delay);
    int32_t count=(int32_t)U32(364);
    U32(364)=count<(int32_t)delay?0:(uint32_t)count-delay;return 1;
}
unsigned native_scheduler_report_tick(void){
    capture_delay_intent(1);
    uint32_t count=U32(364);U32(364)=count?count-1:0;
    if(U8(92)==18){++U8(63);if(!(U8(63)&1))capture_delay_intent(1);}
    return 0;
}
unsigned native_scheduler_quiet_delay(uint32_t current,uint32_t previous){
    if(previous==0&&current&&current<=3)capture_delay_intent(current<=1?5:10);
    return 0;
}
static unsigned transition(unsigned add_flag){
    unsigned mode=U8(92);
    switch(mode){case 15:U8(43)=1;break;case 18:U8(43)=15;break;case 19:U8(43)=3;break;
      case 20:U8(43)=15;U8(1327)=3;break;default:break;}
    U16(150)=0;if(add_flag)U32(360)|=65536u;
    U8(97)=17;U8(107)=25;U8(512)=1;U32(500)=3;
    post(7);return 0;
}
unsigned native_scheduler_transition_a(void){return transition(1);}
unsigned native_scheduler_transition_b(void){return transition(0);}
unsigned native_scheduler_disconnect_watch(void){
    if(U8(128)){
        --U8(128);
        if(!U8(128)){U8(43)=1;U32(328)|=8192u;return 0;}
    }
    if(!U8(496))return 1;
    if(!U8(440))return 2;
    U8(440)=0;U8(444)=0;U8(488)=0;return 3;
}
unsigned native_scheduler_post_link_reset(void){
    U32(328)&=~128u;U32(328)&=~8192u;U8(536)=1;U32(328)|=0x10000000u;
    U32(500)=3;post(7);return 0;
}
unsigned native_scheduler_post_pending_reset(void){
    U32(332)&=~0x40000u;U32(328)&=~128u;U32(328)&=~8192u;U32(328)|=0x10000000u;
    U32(500)=3;post(7);return 0;
}
unsigned native_scheduler_post_link_gate(void){
    U32(328)&=~128u;U32(328)&=~8192u;U8(536)=1;U32(328)|=0x10000000u;
    if(U32(328)&0x8000u){capture_delay_intent(10);return 1;}
    return 0;
}
