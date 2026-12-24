/* Mode20 direct action path: profile flag131!=0. Offline mapped-profile
 * engine (flag131==0) remains excluded. Packet emission is external and
 * observed only in a synthetic oracle. */
#include <stdint.h>
extern uint8_t stock_game[],stock_config[];
extern volatile uint8_t stock_feedback_timer,stock_feedback_a,stock_feedback_b;
extern void service_normal_front_native(void);
extern void service_mode20_report_native(void);
extern void *stock_memcpy(void *,const void *,unsigned);
extern void stock_profile_packet(const uint8_t *,unsigned);

static inline void feedback_clear(void) {
    stock_feedback_timer=stock_feedback_a=stock_feedback_b=0;
}
static inline void feedback_start(const uint8_t *entry) {
    unsigned effect=entry[2];
    stock_feedback_timer=entry[3];
    stock_feedback_a=entry[4]==2?0:(uint8_t)effect;
    stock_feedback_b=entry[4]==1?0:(uint8_t)effect;
}
void __attribute__((noinline)) service_feedback_native(void) {
    uint8_t *g=stock_game;
    if (!g[724] || g[724]==255) return;
    uint32_t buttons=*(uint32_t *)(g+708),previous=*(uint32_t *)(g+252);
    for (unsigned i=0;i<3;i++) {
        const uint8_t *entry=g+725+5*i;
        unsigned index=entry[0];
        if (index>=32) continue; /* known valid indices and unused255 */
        uint32_t bit=1u<<index;
        if (entry[1]==0) {
            if ((buttons&bit) && !(previous&bit)) feedback_start(entry);
            else if (stock_feedback_timer) --stock_feedback_timer;
            else feedback_clear();
        } else if (entry[1]==1) {
            if (buttons&bit) feedback_start(entry);
            else if (previous&bit) feedback_clear();
        }
    }
    stock_config[105]=stock_feedback_a;stock_config[106]=stock_feedback_b;
    *(uint32_t *)(g+252)=buttons;
}
void __attribute__((noinline)) profile_packet_gate_native(const uint8_t *packet,unsigned length) {
    uint8_t *g=stock_game;
    if (g[91] && g[5]<=4) {
        *(uint16_t *)(g+132)=0;
        ++g[5];
        stock_profile_packet(packet,length);
    }
}
void __attribute__((noinline)) profile_direct_report_native(void) {
    uint8_t *g=stock_game,*report=g+708;
    uint8_t out[20];
    uint32_t buttons=*(uint32_t *)report;
    stock_memcpy(out,report+4,4);
    out[4]=(uint8_t)buttons;out[5]=(uint8_t)(buttons>>8);
    stock_memcpy(out+6,report+8,2);
    out[8]=(uint8_t)((buttons>>24)&127);out[9]=(uint8_t)(buttons>>16);
    unsigned gx=*(uint16_t *)(report+10),gy=*(uint16_t *)(report+12);
    out[10]=0;out[11]=(uint8_t)gx;
    out[12]=(uint8_t)(((gx>>8)&15)|(gy<<4));out[13]=(uint8_t)(gy>>4);
    for (unsigned i=14;i<18;i++) out[i]=0;
    if (g[3058]==1) {
        unsigned cx=*(uint16_t *)(g+3060),cy=*(uint16_t *)(g+3062);
        out[14]=(uint8_t)cx;out[15]=(uint8_t)(((cx>>8)&15)|(cy<<4));
        out[16]=(uint8_t)(cy>>4);out[17]=g[3059]==1?3:1;
    }
    out[18]=254;out[19]=0;
    profile_packet_gate_native(out,20);
}
void service_mode20_direct_native(void) {
    if (stock_game[92]!=20) return;
    service_normal_front_native();
    if (!stock_game[99]) return;
    service_mode20_report_native();
    if (stock_game[99]!=1) return;
    if (stock_game[57]) {stock_game[57]=0;return;}
    service_feedback_native();
    if (stock_game[131]) profile_direct_report_native();
}
