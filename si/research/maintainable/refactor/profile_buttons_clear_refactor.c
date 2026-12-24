/* First mapped-profile frame block: button/chord edge actions, raw-axis
 * preparation and normalization. Subsequent analog gates/lane tick/output
 * remain separate. Actions call the actual natural table dispatcher. */
#include <stdint.h>
extern uint8_t stock_game[];
extern void profile_action_native(int32_t);
extern uint8_t analog_normalize_native(unsigned);
extern void service_normal_front_native(void);
extern void service_mode20_report_native(void);
extern void service_feedback_native(void);

unsigned __attribute__((noinline)) profile_buttons_native(void) {
    uint8_t *g=stock_game;
    uint32_t buttons=*(uint32_t *)(g+708);
    ++g[6];g[3123]=0;
    for(unsigned i=0;i<32;i++) {
        if(!(buttons&(1u<<i)))g[1088+i]=0;
        else if(g[1088+i]<=3)++g[1088+i];
    }
    for(unsigned i=0;i<12;i++) {
        uint8_t *a=g+1248+3*i;
        unsigned x=a[0]&127,y=a[1]&127;
        if(x>31||y>31)continue;
        uint32_t bx=1u<<x,by=1u<<y;
        unsigned px=g[1088+x]!=0,py=g[1088+y]!=0,invert=(a[0]|a[1])&128;
        if(a[2]) {
            if(!px){a[2]=0;*(uint32_t *)(g+2988)|=by;}
            else if(!py){a[2]=0;*(uint32_t *)(g+2988)|=bx;}
            else if(!invert)buttons&=~(bx|by);
            else if(a[2]==1){if(!(a[0]&128))buttons&=~bx;if(!(a[1]&128))buttons&=~by;}
        } else if(!invert) {
            if(px&&py){a[2]=1;profile_action_native((int32_t)(32+i));}
            if(g[1088+x]<=3)buttons&=~bx;
            if(g[1088+y]<=3)buttons&=~by;
        } else if(px&&py) {
            a[2]=1;profile_action_native((int32_t)(32+i));
            if(a[2]==1){if(!(a[0]&128))buttons&=~bx;if(!(a[1]&128))buttons&=~by;}
        }
    }
    for(unsigned i=0;i<32;i++) {
        uint32_t bit=1u<<i;
        if(!(buttons&bit)||(*(uint32_t *)(g+2988)&bit))continue;
        if(i==13&&g[3058]==1)continue;
        if((i|8)==14)g[3121]=2;
        profile_action_native((int32_t)i);
    }
    *(uint32_t *)(g+2988)=buttons;
    unsigned previous=g[3008];
    g[2992]=g[712]^128;g[2995]=g[713]^128;
    g[2993]=g[714]^128;g[2996]=g[715]^128;
    (void)analog_normalize_native(0);(void)analog_normalize_native(1);
    g[2994]=g[2997]=g[3000]=g[3003]=g[3006]=g[3009]=0;
    return previous;
}
unsigned service_mapped_buttons_front_native(void) {
    if (stock_game[92]!=20) return 0;
    service_normal_front_native();
    if (!stock_game[99]) return 0;
    service_mode20_report_native();
    if (stock_game[99]!=1) return 0;
    if (stock_game[57]){stock_game[57]=0;return 0;}
    service_feedback_native();
    if (stock_game[131])return 0; /* direct path separate */
    return profile_buttons_native();
}
