/* Mapped-profile motion block, before the six-lane tick. Existing axis
 * gates and profile state native bindings, no real sensor or transport. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
extern void service_mapped_axis_front_native(void);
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
typedef struct {uint8_t id,type,x,y,scale_x,scale_y,curve_x,curve_y;} LongEntry;
_Static_assert(sizeof(Lane)==36 && sizeof(AxisEntry)==9 && sizeof(LongEntry)==8,"stock motion ABI");
static inline Lane *lanes(void){return (Lane *)(stock_game+3636);}
static inline const AxisEntry *entries(void){return (const AxisEntry *)(stock_config+229);}
unsigned __attribute__((noinline)) profile_bank_native(unsigned id) {
    if(id>=128)return 0;
    return (((uint32_t *)(stock_game+3036))[id>>5]>>(id&31))&1u;
}
unsigned __attribute__((noinline)) profile_source_native(int32_t raw_id) {
    unsigned id=(uint8_t)raw_id;uint8_t *g=stock_game;
    if(g[3123]==1)return profile_bank_native(id);
    if(id<32)return (*(uint32_t *)(g+2988)>>id)&1u;
    if(id<44)return g[1250+3*(id-32)]==1;
    if(id>=64&&id<68)return (g[7]>>(id-64))&1u;
    if(id>=68&&id<72)return (g[8]>>(id-64))&1u;
    return 0;
}
void __attribute__((noinline)) profile_curve_native(int16_t *x,int16_t *y,int32_t magnitude) {
    if(magnitude<1)return;
    int16_t factor;
    if(magnitude<=63)factor=(int16_t)(magnitude/2+6);
    else if(magnitude<=99)factor=(int16_t)(magnitude-26);
    else factor=(int16_t)((uint32_t)magnitude*2u-126u);
    *x=(int16_t)((int32_t)*x*factor/magnitude);
    *y=(int16_t)((int32_t)*y*factor/magnitude);
}
typedef struct {int32_t x,y;} MotionPair;
static int8_t motion_activity(unsigned axis){return (int8_t)stock_game[3007+axis];}
static unsigned allowed(unsigned axis) {
    return motion_activity(axis)>=1 && (entries()[axis].type!=14||entries()[axis].threshold!=0);
}
static MotionPair curve_axis(unsigned axis,int8_t sx,int8_t sy) {
    int16_t x=(int8_t)stock_game[3001+axis],y=(int8_t)stock_game[3004+axis];
    profile_curve_native(&x,&y,motion_activity(axis));
    return (MotionPair){(int32_t)x*sx/80,(int32_t)y*sy/80};
}
static MotionPair regular_pair(int8_t sx,int8_t sy) {
    if(allowed(1))return curve_axis(1,sx,sy);
    if(allowed(2))return curve_axis(2,sx,sy);
    return (MotionPair){0,0};
}
static MotionPair type11_pair(unsigned axis) {
    return curve_axis(axis,(int8_t)entries()[axis].scale_x,(int8_t)entries()[axis].scale_y);
}
static inline void offsets(MotionPair p) {
    *(int16_t *)(stock_game+3022)=(int16_t)p.x;
    *(int16_t *)(stock_game+3024)=(int16_t)p.y;
}
static void allocate11(unsigned x,unsigned y) {
    uint8_t *g=stock_game;
    if(!g[3018]){
        for(unsigned i=0;i<6;i++) {
            Lane *l=&lanes()[i];
            if((int8_t)l->type>=0||l->status1)continue;
            l->field0=0;l->type=11;l->source=243;
            l->x=l->target_x=(uint16_t)x*32;l->y=l->target_y=(uint16_t)y*32;
            l->arg12=l->arg13=0;l->counter=0;l->state22=0;g[3018]=3;break;
        }
    }
    g[3020]=10;
}
void __attribute__((noinline)) profile_motion_native(void) {
    uint8_t *g=stock_game;
    int16_t sensor_x=*(int16_t *)(g+718),sensor_y=*(int16_t *)(g+720);
    *(int16_t *)(g+3054)=sensor_x;*(int16_t *)(g+3056)=sensor_y;
    MotionPair p={0,0};
    for(unsigned i=0;i<6;i++) {
        const Lane *l=&lanes()[i];
        if(l->type==34||l->type==11){g[3018]=2;break;}
        if(l->type==31){
            g[3019]=2;
            if(profile_source_native((int8_t)l->source)){
                if((motion_activity(1)>=1&&entries()[1].type!=14)||entries()[1].threshold)
                    p=curve_axis(1,(int8_t)l->arg14,(int8_t)l->step_type);
                else if(allowed(2))p=curve_axis(2,(int8_t)l->arg14,(int8_t)l->step_type);
                p.x+=(int32_t)(int8_t)l->arg12*sensor_x/48;
                p.y+=(int32_t)(int8_t)l->arg13*sensor_y/48;
            }
            break;
        }
    }
    if(g[3019]){--g[3019];g[3018]=g[3020]=0;offsets(p);return;}
    if(g[3018])--g[3018];
    unsigned cx=0,cy=0,active=0;
    const LongEntry *rows=(const LongEntry *)(stock_config+256);
    for(unsigned i=0;i<6;i++) {
        unsigned row=g[3027+i];if(row>=15)continue;
        const LongEntry *e=&rows[row];
        if(g[3058]==1&&e->id==13)continue;
        if(!(g[3033]==1&&e->type==15)&&!profile_source_native((int8_t)e->id))continue;
        if(e->type==34){
            p=(MotionPair){0,0};
            for(unsigned axis=1;axis<=2;axis++)if(entries()[axis].type==11&&motion_activity(axis)>=1)p=type11_pair(axis);
            p.x+=(int8_t)e->curve_x;p.y+=(int8_t)e->curve_y;
        }else p=regular_pair((int8_t)e->curve_x,(int8_t)e->curve_y);
        p.x+=(int32_t)(int8_t)e->scale_x*sensor_x/48;
        p.y+=(int32_t)(int8_t)e->scale_y*sensor_y/48;
        cx=e->x;cy=e->y;active=1;break;
    }
    unsigned suppress=g[3058]!=0;
    for(unsigned i=0;i<6;i++)if(lanes()[i].type==21&&(lanes()[i].arg14&2)){suppress=1;break;}
    if(!active&&!suppress){
        for(unsigned axis=0;axis<2;axis++){
            if(entries()[axis].type!=11||motion_activity(axis)<1)continue;
            p=type11_pair(axis);cx=entries()[axis].x;cy=entries()[axis].y;active=1;
        }
    }
    offsets(p);
    if(active)allocate11(cx,cy);else if(g[3020])--g[3020];
}
void service_mapped_motion_front_native(void) {
    service_mapped_axis_front_native();
    profile_motion_native();
}
