/* Native charge/OTG event translation. Pure RAM state and explicit event
 * intent; no actual power control, indicator effect or event delivery. */
#include <stdint.h>
extern volatile unsigned char game[];
extern const unsigned char otg_event_name[];
extern void capture_otg_event(const uint8_t *event);
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put32(volatile uint8_t *p,uint32_t x){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(x>>(8*i));}
static void emit_otg(unsigned code){
    volatile uint8_t event[20];for(unsigned i=0;i<20;++i)event[i]=0;
    event[0]=4;put32(event+4,0x4f544700u);event[8]=(uint8_t)code;
    put32(event+12,(uint32_t)(uintptr_t)otg_event_name);
    capture_otg_event((const uint8_t*)event);
}
int native_charging_event(unsigned ignored,const uint8_t *event){
    (void)ignored;
    if(event[0]!=4||get32(event+4)!=0x43484700u)return 0;
    volatile uint32_t *state=(volatile uint32_t*)(game+336);
    switch(event[8]){
    case 0:*state=1;break;
    case 1:*state=2;break;
    case 2:*state=4;break;
    case 3:*state=3;emit_otg(3);break;
    case 4:emit_otg(2);*state=5;break;
    case 5:*state=6;break;
    default:*state=7;break;
    }
    return 0;
}
