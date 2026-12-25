/* Remaining diagnostic software scheduler lifecycle islands. Capture the
 * actual known command/post/delay ABI only; not a connection or real task. */
#include <stdint.h>
extern volatile unsigned char game[],config[];
extern const unsigned char descriptors[];
extern void capture_delay_intent(unsigned);
extern void capture_post_intent(const void*,unsigned,unsigned,unsigned);
extern void capture_command_intent(const void*,...);
#define U8(off) (game[(off)])
#define U16(off) (*(volatile uint16_t*)(game+(off)))
#define U32(off) (*(volatile uint32_t*)(game+(off)))
static void post(unsigned code){capture_post_intent(descriptors+696,0x400000u+code,0,0);}
static void disconnect(void){capture_command_intent(descriptors,(unsigned)U8(88),0x13u);}
unsigned native_scheduler_timeout_route(void){return U8(61)==1?0:1;}
unsigned native_scheduler_connect_flags(void){
    if(U8(61)!=1)return 0;
    U8(97)=1;U8(107)=8;U8(512)=1;return 1;
}
unsigned native_scheduler_link_delay(void){
    if(U8(488)&&U8(96)&&(U8(92)==15||U8(92)==19))capture_delay_intent(2);return 0;
}
unsigned native_scheduler_disconnect_clear(void){
    disconnect();
    U8(488)=0;U8(444)=0;U8(440)=0;U16(138)=0;U8(496)=0;
    U32(332)&=~0x40000u;U32(500)=2;post(2);return 0;
}
unsigned native_scheduler_retry_request(void){
    capture_command_intent(descriptors+80,(unsigned)U8(88),12u,6u,2u,0u);return 0;
}
unsigned native_scheduler_report_select(void){
    if(U8(92)==19)return 0;
    if(U8(92)!=18)return 1;
    if(U8(121)==49)return 2;
    if(U8(121)!=63)return 3;
    return 4;
}
unsigned native_scheduler_first_post(void){
    U8(97)=1;U8(107)=8;U8(512)=1;U32(500)=1;post(4);return 0;
}
unsigned native_scheduler_loop_post(void){
    capture_delay_intent(1);if(!U32(500))post(1);return 0;
}
unsigned native_scheduler_disconnect_retry(void){
    disconnect();
    if(U8(348))return 1;
    U16(152)=0;U32(500)=7;post(10);return 0;
}
unsigned native_scheduler_clear_countdown(void){
    if(!U8(488))return 0;
    U16(154)=0;return 1;
}
unsigned native_scheduler_retry_tick(void){
    if(U8(440)){U8(440)=0;U8(444)=0;U8(488)=0;disconnect();}
    ++U16(152);capture_delay_intent(1);
    /* Actual 0x1e03db8 always returns 1 (verified stock two instructions). */
    uint32_t flags=U32(328);
    if(flags&0x1000000u){U32(328)=flags&~0x1000000u;return 0;}
    if(flags&0x10000000u)return 1;
    return U16(152)<81?2:3;
}
unsigned native_scheduler_retry_after_callback(void){
    if(U32(328)&0x10000000u)return 0;
    return U16(152)<81?1:2;
}
unsigned native_scheduler_pre_store(uint8_t scratch[6]){
    /* Only the RAM state and explicitly authored scratch bytes. Stop before
     * stock storage callback, never issue a write intent or operation. */
    U8(440)=1;U16(138)=0;U8(520)=0;
    if(U8(46)!=198)return 0;
    U8(46)=255;U32(328)|=0x1000000u;U32(328)&=~0x400000u;
    scratch[0]=85;scratch[1]=U8(27);scratch[2]=config[0];scratch[3]=U8(34);scratch[5]=255;
    return 1;
}
