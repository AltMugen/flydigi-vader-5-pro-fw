/* Additional pure state/timeout islands. Delay is an explicit observed request,
 * never a real clock or interrupt action. Boundaries before unknown calls. */
#include <stdint.h>
extern volatile unsigned char game[],config[];
extern void capture_delay_intent(unsigned ticks);
#define U8(off) (game[(off)])
#define U16(off) (*(volatile uint16_t*)(game+(off)))
#define U32(off) (*(volatile uint32_t*)(game+(off)))
unsigned native_scheduler_countdown(void){
    if(!U16(154))return 0;
    --U16(154);if(U16(154))return 0;
    U8(61)=0;U8(101)=0;return 1;
}
unsigned native_scheduler_counter_a(void){
    ++U16(150);if(U16(150)==1)capture_delay_intent(3);
    return U16(150)>=250?1:0;
}
unsigned native_scheduler_counter_b(void){
    ++U16(150);if(U16(150)==1)capture_delay_intent(3);
    if(U16(150)<250)return 0;
    U8(61)=1;return 1;
}
unsigned native_scheduler_after_setup(void){
    U8(340)=1;U16(158)=0;U8(107)=25;U8(512)=1;U32(500)=4;U8(47)=1;return 0;
}
unsigned native_scheduler_mode_report(void){
    unsigned mode=U8(92);
    if(mode==15){U32(328)|=8192u;U8(43)=1;}
    else if(mode==19){U32(328)|=8192u;U8(43)=3;}
    else if(mode==18){U8(121)=63;U8(128)=100;}
    if(U8(97)!=17)U8(49)=0;
    else if(!U8(344))U8(49)=100;
    return 0;
}
unsigned native_scheduler_reset(void){
    U8(99)=0;U8(103)=0;config[92]=2;
    if(U8(92)==20)return 1;
    U8(1327)=0;U8(101)=1;U8(47)=1;U8(488)=0;U8(440)=0;U8(444)=0;U32(328)&=~8192u;return 0;
}
unsigned native_scheduler_after_reset(void){
    U8(61)=1;U8(340)=1;U16(158)=0;U8(97)=1;U8(107)=8;U8(512)=1;U32(500)=4;return 0;
}
unsigned native_scheduler_pending_mode(void){
    if(!U8(348)||U32(500)!=0)return 0;
    U8(92)=18;U32(500)=2;return 1;
}
