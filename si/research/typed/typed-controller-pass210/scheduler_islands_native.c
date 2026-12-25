/* Typed RAM-only scheduler state islands. Each function returns a semantic
 * continuation selector, before any unqualified timer/radio/hardware call.
 * No scheduler execution, device or persistent operation. */
#include <stdint.h>
extern volatile unsigned char game[];
#define U8(off) (game[(off)])
#define U16(off) (*(volatile uint16_t*)(game+(off)))
#define U32(off) (*(volatile uint32_t*)(game+(off)))
unsigned native_scheduler_timeout(void){
    if(U8(290)&1)return 0;
    if(U16(150)<3)return 1;
    U16(150)=0;U32(360)|=1u<<16;U8(97)=17;U8(107)=25;
    U8(512)=1;U32(500)=3;U8(1327)=U8(92)==20?3:0;return 2;
}
unsigned native_scheduler_watchdog(void){
    U32(328)&=~8192u;
    if(U8(44)&&!--U8(44))U8(99)=1;
    if(!U8(496))return 0;
    return U8(348)?2:1;
}
unsigned native_scheduler_mode_gate(void){
    unsigned mode=U8(92);
    if(mode>20||!(0x1c8000u&(1u<<mode)))return 0;
    uint32_t flags=U32(288);U32(360)=flags;
    if(flags&65536u)return 1;
    if(U16(150)<2)return 2;
    U16(150)=0;U32(360)=flags|65536u;U8(97)=17;U8(107)=25;U8(512)=1;return 3;
}
unsigned native_scheduler_start_state(void){
    unsigned mode=U8(92),status=1,enable=0,code=17,timer=0;
    U8(101)=0;U8(47)=1;U8(488)=0;U8(444)=0;U8(440)=0;U8(1327)=0;
    if(mode==18||mode==19){}
    else if(mode==15){
        if(!U8(41)){status=0;enable=1;code=1;timer=200;}
    }else{status=0;enable=1;code=1;timer=200;}
    U8(62)=status;U16(154)=timer;U8(61)=enable;U8(101)=enable;
    U8(97)=code;U32(328)&=~8192u;return 0;
}
unsigned native_scheduler_report_watch(void){
    if(!U8(488))return 0;
    unsigned flags=U8(440);
    if(!U8(444)){
        if(flags&1){U8(97)=17;U8(58)=0;U8(59)=0;}U8(440)=0;
        return 2;
    }
    if(!(flags&1))return 1;
    if(!U8(49))return 2;
    --U8(49);
    return (U8(49)|U8(344))?2:3;
}
unsigned native_scheduler_report_account(void){
    if(!U8(444))return 0;
    if(U32(452)<=U32(448)+2u)return 1;
    unsigned n=(uint8_t)(U8(106)+1);U8(106)=n>=6?6:n;
    if((int32_t)U32(364)<=0){U32(448)=0;U32(452)=0;}
    return 0;
}
unsigned native_scheduler_clear_pending(void){
    U8(496)=0;U8(536)=0;
    if(U8(92)!=18||U8(120)<3||!(U32(332)&(1u<<18))||!(U8(290)&1))return 0;
    return 1;
}
unsigned native_scheduler_mode_start(void){
    switch(U8(92)){
    case 15:if(U8(41)){U8(42)=10;U8(43)=2;}else U8(43)=1;break;
    case 18:U8(43)=15;break;
    case 19:U8(43)=3;break;
    case 20:U8(92)=20;U8(43)=15;U8(1326)=1;U8(1327)=1;U8(97)=1;U8(107)=8;return 1;
    default:break;
    }
    U8(61)=1;return 0;
}
unsigned native_scheduler_disconnect_gate(void){
    if(!U8(224))return 0;
    if(U8(92)!=18)return 1;
    if(U32(332)&0xc0000u)return 2;
    if((U32(328)&0x8000000u)||!U8(48))return 3;
    if(U8(120)<3)return 4;
    return 5;
}
unsigned native_scheduler_link_flags(void){
    uint32_t flags=U32(328);
    flags=U8(516)?flags|0x10000000u:flags&~128u;
    U32(328)=flags;
    if(!(flags&128u)||!(flags&8192u))return 0;
    if(U8(92)==18&&U8(120)<3)return 0;
    return 1;
}
