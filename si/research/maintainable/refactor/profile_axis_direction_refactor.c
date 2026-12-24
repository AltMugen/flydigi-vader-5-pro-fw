/* Mapped-profile axis gate pair, bounded through the next motion stage.
 * Extern adjustment callback remains a synthetic input fixture. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
extern unsigned service_mapped_buttons_front_native(void);
extern void profile_action_native(int32_t);
typedef unsigned (*Adjustment)(int8_t *,unsigned);
typedef struct {
    uint8_t field0,status1,source,type;
    uint16_t x,y,target_x,target_y;
    uint8_t arg12,arg13,arg14,step_type;
    int16_t delta_x,delta_y;
    uint16_t counter;
    uint8_t state22,state23,state24,field25,field26,field27,field28,field29;
    uint8_t arg30,field31,arg32,arg33,field34,field35;
} Lane;
typedef struct {uint8_t type,x,y,scale_x,scale_y,field5,field6,field7,threshold;} AxisEntry;
_Static_assert(sizeof(Lane)==36 && sizeof(AxisEntry)==9 && offsetof(Lane,field29)==29,"stock profile ABI");
static inline Lane *lanes(void){return (Lane *)(stock_game+3636);}
void __attribute__((noinline)) profile_analog_allocate_native(unsigned source) {
    unsigned axis=(uint8_t)(source+16);
    if(axis>2)return;
    const AxisEntry *e=(const AxisEntry *)(stock_config+229)+axis;
    if(e->type!=10 && e->type!=13)return;
    unsigned i;
    for(i=0;i<6;i++)if((int8_t)lanes()[i].type<0&&!lanes()[i].status1)break;
    if(i==6)return;
    Lane *l=&lanes()[i];l->field0=0;l->type=e->type;l->source=(uint8_t)source;
    l->x=(uint16_t)e->x*32;l->y=(uint16_t)e->y*32;
    if(e->type==10){
        int8_t adjust[2];Adjustment callback=*(Adjustment *)(stock_game+272);
        (void)callback(adjust,2);
        l->x=(uint16_t)(l->x+adjust[0]/8);l->y=(uint16_t)(l->y+adjust[1]/8);
    }
    l->target_x=l->x;l->target_y=l->y;
    l->arg12=e->scale_x;l->arg13=e->scale_y;l->counter=0;
    l->state22=e->field6;l->field28=l->field29=0;
    stock_game[3013+axis]=3;
}
unsigned __attribute__((noinline)) profile_direction_native(int8_t x,int8_t y) {
    int8_t ax=(int8_t)(x<0?-(int)x:x),ay=(int8_t)(y<0?-(int)y:y);
    if(ax<=ay)return y>0?2u:0u;
    return x>0?1u:3u;
}
static void gate10(unsigned axis,int8_t activity) {
    uint8_t *g=stock_game;
    for (unsigned i=0;i<6;i++) {
        const Lane *l=&lanes()[i];
        unsigned blocked=(l->type==20+axis || l->type==22)&&(l->arg14&2);
        if (!axis && l->type>=40 && l->type<=42 &&
            (l->step_type==7 || l->step_type==8) && l->field0==1)blocked=1;
        if(!blocked)continue;
        if(!axis)g[3016]=6;
        g[3010+axis]=g[3013+axis]=0;return;
    }
    if(!axis&&g[3016]){
        --g[3016];g[3010]=g[3013]=0;return;
    }
    if(g[3013+axis])--g[3013+axis];
    for(unsigned i=0;i<6;i++)if(lanes()[i].type==10&&lanes()[i].source==240+axis)g[3013+axis]=3;
    if(activity<1){if(g[3010+axis])--g[3010+axis];return;}
    if(!g[3013+axis])profile_analog_allocate_native(240+axis);
    g[3010+axis]=5;
}
static void gate14(unsigned axis,int8_t activity) {
    uint8_t *g=stock_game;
    uint8_t *flag=g+(axis?7:8);
    if(activity<81){*flag=0;return;}
    unsigned shift=profile_direction_native((int8_t)g[3001+axis],(int8_t)g[3004+axis])+(axis?0:4);
    uint8_t mask=(uint8_t)(1u<<shift);
    if(*flag!=mask)profile_action_native((int32_t)(64+shift));
    *flag=mask;
}
void __attribute__((noinline)) profile_axis_gates_native(unsigned previous_axis1) {
    uint8_t *g=stock_game;
    const AxisEntry *entries=(const AxisEntry *)(stock_config+229);
    if(entries[0].type==10)gate10(0,(int8_t)g[3007]);
    else if(entries[0].type==14)gate14(0,(int8_t)g[3007]);
    if(entries[1].type==10)gate10(1,(int8_t)g[3008]);
    else if(entries[1].type==14)gate14(1,(int8_t)g[3008]);
    else if(entries[1].type==13){
        unsigned prior=previous_axis1;
        for(unsigned i=0;i<6;i++)if(lanes()[i].type>=21&&lanes()[i].type<=23)prior|=1;
        if(!prior&&(int8_t)g[3008]>=1)profile_analog_allocate_native(241);
        if((int8_t)g[3008]>=1)g[3011]=1;else if(g[3011])--g[3011];
    }
}
void service_mapped_axis_front_native(void) {
    unsigned prior=service_mapped_buttons_front_native();
    profile_axis_gates_native(prior);
}
