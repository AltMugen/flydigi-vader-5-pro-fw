/* Mapped-profile lane iteration with analog follow/ease/trigger.
 * No external packet operation is executed by its test oracle. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
extern volatile uint8_t stock_profile_inhibit;
extern void service_mapped_motion_front_native(void);
extern void profile_lane_reset_native(unsigned),profile_lane_step_native(unsigned,unsigned);
extern unsigned profile_source_native(int32_t);
extern void profile_direct_report_native(void);
extern uint8_t lane_report_native(volatile uint8_t *,unsigned);
extern void stock_lane_packet(const uint8_t *,unsigned);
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
_Static_assert(sizeof(Lane)==36 && offsetof(Lane,arg30)==30,"stock lane ABI");
static inline Lane *lanes(void){return (Lane *)(stock_game+3636);}
static inline unsigned query(unsigned id){return profile_source_native((int8_t)id);}
static inline void increment(Lane *l){if(l->counter<255)++l->counter;}
unsigned __attribute__((noinline)) profile_saturate_native(unsigned index) {
    Lane *l=&lanes()[index];unsigned result=0;
    int16_t x=(int16_t)l->x,y=(int16_t)l->y;
    if(x<=0){l->x=0;result=1;}else if(x>=8188){l->x=8188;result=1;}
    if(y<=0){l->y=0;result=1;}else if(y>=8188){l->y=8188;result=1;}
    return result;
}
unsigned __attribute__((noinline)) profile_limit_native(int32_t level,int32_t magnitude,int8_t *x,int8_t *y) {
    if(level>5)return 0;
    int32_t limit=level<1?0:level==1?2:level==2?16:level==3?48:127;
    if(magnitude>limit){*x=(int8_t)(limit**x/magnitude);*y=(int8_t)(limit**y/magnitude);}
    return 1;
}
static void macro_axis(Lane *l,unsigned axis,unsigned reverse) {
    uint8_t *g=stock_game;int8_t x=(int8_t)g[2992+axis],y=(int8_t)g[2995+axis];
    if(reverse){x=(int8_t)-(int)x;y=(int8_t)-(int)y;}
    if(!l->state23&&(int8_t)g[3007+axis]<1)x=y=0;
    else{l->state23=1;(void)profile_limit_native(l->counter,(int8_t)g[2998+axis],&x,&y);}
    l->x=(uint16_t)((int32_t)l->target_x+(int32_t)x*l->arg12/4);
    l->y=(uint16_t)((int32_t)l->target_y+(int32_t)y*l->arg13/4);
}
static void macro_lane(unsigned i) {
    Lane *l=&lanes()[i];
    if(query(l->field31)){profile_lane_reset_native(i);return;}
    if(l->type==42&&!query(l->source)){profile_lane_reset_native(i);return;}
    if(l->type==41&&query(l->source)){l->counter=0;return;}
    if(!l->field0){if(l->arg33){--l->arg33;return;}l->field0=1;}
    if(!l->arg32){profile_lane_step_native(i,l->arg30);return;}
    --l->arg32;
    switch(l->step_type){
    case 1:break;
    case 2:if(l->counter){l->x=(uint16_t)(l->x+l->delta_x);l->y=(uint16_t)(l->y+l->delta_y);}break;
    case 3:case 7:macro_axis(l,0,0);break;
    case 4:macro_axis(l,1,0);break;
    case 5:case 8:macro_axis(l,0,1);break;
    case 6:macro_axis(l,1,1);break;
    default:profile_lane_reset_native(i);break;
    }
    increment(l);
}
static void center_motion(unsigned i) {
    uint8_t *g=stock_game;Lane *l=&lanes()[i];
    int32_t x=(int32_t)l->arg12**(int16_t *)(g+3054)/6;
    int32_t y=(int32_t)l->arg13**(int16_t *)(g+3056)/6;
    if((int8_t)g[3008]>=1){
        x+=(int32_t)l->arg14*(int8_t)g[3002]/80;
        y+=(int32_t)l->step_type*(int8_t)g[3005]/80;
    }
    l->x=(uint16_t)(l->x+x);l->y=(uint16_t)(l->y+y);
    (void)profile_saturate_native(i);
    *(uint16_t *)(g+3060)=(uint16_t)((int16_t)l->x/4);
    *(uint16_t *)(g+3062)=(uint16_t)((int16_t)l->y/4);
    l->field0=g[3059]=(uint8_t)((*(uint32_t *)(g+2988)>>13)&1u);
}
static void hold_motion(unsigned i) {
    uint8_t *g=stock_game;Lane *l=&lanes()[i];
    if(l->source>31){profile_lane_reset_native(i);return;}
    if(*(uint32_t *)(g+2988)&(1u<<l->source)){
        if(l->counter){l->counter=0;l->delta_x=0;}
        l->delta_x=(int16_t)((uint16_t)l->delta_x+1);
    }else{
        if(!l->counter&&l->delta_x<=11){
            int32_t x=(int16_t)l->x,y=(int16_t)l->y,tx=l->target_x,ty=l->target_y;
            if(x<tx+200&&ty<y+200&&tx<x+200&&y<ty+200){profile_lane_reset_native(i);return;}
        }
        ++l->counter;
    }
    if(l->counter>(unsigned)l->arg14*10){profile_lane_reset_native(i);return;}
    if(l->state22){--l->state22;return;}
    if(!l->field0){l->delta_x=0;l->field0=1;}
    if(l->counter)return;
    l->x=(uint16_t)(l->x+(int32_t)*(int16_t *)(g+3054)*(int8_t)l->arg12/48);
    l->y=(uint16_t)(l->y+(int32_t)*(int16_t *)(g+3056)*(int8_t)l->arg13/48);
    (void)profile_saturate_native(i);
}
extern void profile_follow_native(unsigned,unsigned),profile_ease_native(unsigned,unsigned),profile_trigger_native(unsigned,unsigned,unsigned);
static void tick_lane(unsigned i) {
    uint8_t *g=stock_game;Lane *l=&lanes()[i];
    switch(l->type){
    case 1:
        if(!query(l->source)){profile_lane_reset_native(i);return;}
        if(l->state22)--l->state22;else l->field0=1;return;
    case 2:{
        int8_t sample;Adjustment callback=*(Adjustment *)(g+272);(void)callback(&sample,1);
        if(l->counter>=(4u|((uint8_t)sample>>6))){profile_lane_reset_native(i);return;}
        l->field0=1;increment(l);return;}
    case 3:
        if(!query(l->source)){profile_lane_reset_native(i);return;}l->field0=1;return;
    case 4:
        if(!query(l->source)){profile_lane_reset_native(i);return;}
        if(l->counter<=4){++l->x;++l->y;}l->field0=1;increment(l);return;
    case 5:
        if(!l->counter){l->field0=1;l->counter=1;return;}
        profile_lane_reset_native(i);
        for(unsigned j=0;j<6;j++)if(lanes()[j].type==11){profile_lane_reset_native(j);g[3018]=30;}
        for(unsigned j=0;j<6;j++)if(lanes()[j].type==10){profile_lane_reset_native(j);g[3013]=30;}
        return;
    case 7:
        if(query(l->source)){l->field0=0;l->counter=0;return;}
        if(!l->field0){l->field0=1;l->counter=1;return;}
        if(l->counter>=4)profile_lane_reset_native(i);increment(l);return;
    case 11:
        if(!g[3020]){profile_lane_reset_native(i);return;}
        l->x=(uint16_t)(l->x+*(int16_t *)(g+3022));l->y=(uint16_t)(l->y+*(int16_t *)(g+3024));
        if(profile_saturate_native(i))profile_lane_reset_native(i);else l->field0=1;increment(l);return;
    case 23:
        if(!query(l->source)){profile_lane_reset_native(i);return;}
        if(!l->field0){if((int8_t)g[3008]<1)return;l->field0=1;}
        for(unsigned j=0;j<6;j++){unsigned t=lanes()[j].type;if(t<=27&&(0x09700000u&(1u<<t))){l->state23=1;return;}}
        if(l->state23==1){if(g[3008])return;l->state23=0;}
        {
            int16_t x=(int16_t)(l->x+(int32_t)(int8_t)g[3002]*l->arg12/80),y=(int16_t)(l->y+(int32_t)(int8_t)g[3005]*l->arg13/80);
            l->x=(uint16_t)(x< -4095?-4096:x>=12284?12284:x);l->y=(uint16_t)(y< -4095?-4096:y>=12284?12284:y);
        }
        l->field0=1;increment(l);return;
    case 30:
        if(!query(l->source)){profile_lane_reset_native(i);return;}
        l->field0=l->counter<=l->arg12;
        l->counter=l->counter<=(unsigned)l->arg12+l->arg13?(uint16_t)(l->counter+1):0;return;
    case 31:
        if(!query(l->source)){profile_lane_reset_native(i);return;}
        if(l->state22){--l->state22;return;}
        l->x=(uint16_t)(l->x+*(int16_t *)(g+3022));l->y=(uint16_t)(l->y+*(int16_t *)(g+3024));
        if(profile_saturate_native(i)){l->field0=0;l->counter=0;l->state22=2;l->x=l->target_x;l->y=l->target_y;}else l->field0=1;
        return;
    case 32:
        if(!g[3058]){profile_lane_reset_native(i);return;}center_motion(i);return;
    case 33:{
        if(l->counter>=l->arg14){if(!query(l->source))profile_lane_reset_native(i);return;}
        int32_t dx=l->delta_x,dy=l->delta_y;
        if(l->counter<=3){static const uint8_t factor[4]={0,2,16,48};dx=dx*factor[l->counter]/128;dy=dy*factor[l->counter]/128;}
        l->x=(uint16_t)(l->x+dx);l->y=(uint16_t)(l->y+dy);l->field0=1;increment(l);return;}
    case 35:hold_motion(i);return;
    case 36:
        if(!query(l->source)){g[3058]=0;profile_lane_reset_native(i);return;}center_motion(i);return;
    case 40:case 41:case 42:macro_lane(i);return;
    case 10:case 13:
        if(l->source!=240&&l->source!=241){profile_lane_reset_native(i);return;}
        if(l->type==10)profile_follow_native(i,l->source-240u);else profile_ease_native(i,l->source-240u);
        return;
    case 20:profile_trigger_native(i,l->arg14&1u,0);return;
    case 22:
        if(!l->state24){if((int8_t)g[3008]<1){profile_trigger_native(i,l->arg14&1u,0);return;}l->state24=1;}
        /* fall through */
    case 21:profile_trigger_native(i,l->arg14&1u,1);return;
    default:profile_lane_reset_native(i);return;
    }
}
void __attribute__((noinline)) profile_lane_tick_native(void) {
    uint8_t *g=stock_game;
    for(unsigned i=0;i<6;i++)tick_lane(i);
    if(g[3035])--g[3035];
    for(unsigned i=0;i<6;i++){unsigned t=lanes()[i].type;if(t<=27&&(0x09702000u&(1u<<t))){g[3035]=8;break;}}
    if(g[3035])for(unsigned i=0;i<6;i++)if(lanes()[i].type==30||lanes()[i].type==3)lanes()[i].field0=0;
}
void __attribute__((noinline)) profile_lane_guard_native(const uint8_t *data) {
    uint8_t *g=stock_game;
    if(stock_profile_inhibit){--stock_profile_inhibit;return;}
    if(g[5]<=4){*(uint16_t *)(g+132)=0;++g[5];stock_lane_packet(data,16);}
}
void __attribute__((noinline)) profile_output_native(void) {
    uint8_t *g=stock_game,mode=g[3026];
    uint8_t scratch[17];
    if(mode==3)return;
    if(mode==2){
        profile_direct_report_native();
        if(g[3058]==1){if(lane_report_native(scratch,1))profile_lane_guard_native(scratch);return;}
        for(unsigned i=0;i<6;i++){
            lanes()[i].status1=0;
            if(g[572+i]==1){g[572+i]=0;g[3065+5*i]=(uint8_t)(4*i);g[3095+i]=3;}
        }
        unsigned n=0;
        for(unsigned i=0;i<6&&n<3;i++)if(g[3095+i]){
            g[3095+i]=0;
            for(unsigned j=0;j<5;j++)scratch[n*5+j]=g[3065+5*i+j];
            ++n;
        }
        scratch[15]=(uint8_t)n;
        if(n)profile_lane_guard_native(scratch);
        return;
    }
    if(mode==1){if(!(g[6]&1))profile_direct_report_native();}
    else if(g[3121]){--g[3121];profile_direct_report_native();}
    else if(g[3058]==1){g[3121]=255;profile_direct_report_native();}
    if(lane_report_native(scratch,0)){
        if(mode!=1||(g[6]&1))profile_lane_guard_native(scratch);
    }else{
        uint16_t *field=(uint16_t *)(g+132);
        if((*field)++>=601){*field=0;g[5]=0;}
    }
}
void service_mapped_full_scoped_native(void) {
    service_mapped_motion_front_native();
    profile_lane_tick_native();
    profile_output_native();
}
