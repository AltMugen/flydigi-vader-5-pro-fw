/* Natural mapped-profile table action dispatch. Existing native lane
 * reset/load/allocation helpers retained; registered two-byte adjustment
 * callback remains a synthetic input boundary in diagnostics. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
extern void profile_lane_reset_native(unsigned);
extern void profile_lane_step_native(unsigned,unsigned);
extern unsigned profile_lane_allocate_native(unsigned,unsigned);
typedef struct {
    uint8_t field0,status1,source,type;
    uint16_t x,y,target_x,target_y;
    uint8_t arg12,arg13,arg14,step_type;
    int16_t delta_x,delta_y;
    uint16_t counter;
    uint8_t state22,state23,state24,field25,field26,field27,field28,field29;
    uint8_t arg30,field31,arg32,arg33,field34,field35;
} Lane;
typedef struct {uint8_t id,type,x,y;} ShortEntry;
typedef struct {uint8_t id,type,x,y,arg12,arg13,arg14,step_type;} LongEntry;
_Static_assert(sizeof(Lane)==36 && offsetof(Lane,field34)==34,"stock lane ABI");
_Static_assert(sizeof(ShortEntry)==4 && sizeof(LongEntry)==8,"stock record ABI");
typedef unsigned (*Adjustment)(int8_t *,unsigned);
static inline Lane *lanes(void) {return (Lane *)(stock_game+3636);}
static inline unsigned free_lane(void) {
    for (unsigned i=0;i<6;i++) if ((int8_t)lanes()[i].type<0 && !lanes()[i].status1) return i;
    return 6;
}
static inline unsigned replaceable(unsigned type) {
    switch(type) {case 13:case 20:case 21:case 22:case 24:case 27:return 1;default:return 0;}
}
void __attribute__((noinline)) profile_short_allocate_native(unsigned row,unsigned flag) {
    unsigned i=free_lane();if (i==6) return;
    Lane *lane=&lanes()[i];const ShortEntry *e=(const ShortEntry *)(stock_config+376)+row;
    lane->field0=0;lane->type=e->type;lane->source=e->id;
    lane->x=(uint16_t)e->x*32;lane->y=(uint16_t)e->y*32;
    int8_t adjust[2];Adjustment callback=*(Adjustment *)(stock_game+272);
    (void)callback(adjust,2);
    lane->x=(uint16_t)(lane->x+adjust[0]/8);lane->y=(uint16_t)(lane->y+adjust[1]/8);
    lane->target_x=lane->x;lane->target_y=lane->y;
    lane->counter=0;lane->state22=(uint8_t)flag;
}
static void short_replace(const ShortEntry *e) {
    for (unsigned i=0;i<6;i++) if (replaceable(lanes()[i].type)) {
        Lane *l=&lanes()[i];l->type=e->type;l->source=e->id;
        l->x=l->target_x=(uint16_t)e->x*32;
        l->y=l->target_y=(uint16_t)e->y*32;
        l->counter=0;l->state22=0;return;
    }
}
static void short_step(const ShortEntry *e,unsigned row) {
    for (unsigned i=0;i<6;i++) {
        const Lane *l=&lanes()[i];
        if (l->type>=40 && l->type<=42 && l->field34==row) return;
    }
    unsigned i=free_lane();if(i==6)return;
    Lane *l=&lanes()[i];
    l->field0=0;l->type=e->type;l->source=e->id;
    l->arg30=e->x;l->field31=e->y;l->field34=(uint8_t)row;
    profile_lane_step_native(i,e->x);
}
static void special_lane(void) {
    *(uint16_t *)(stock_game+3060)=1024;*(uint16_t *)(stock_game+3062)=1024;
    Lane *l=&lanes()[5];l->field0=0;l->source=255;l->type=32;
    l->x=l->y=l->target_x=l->target_y=4096;l->arg12=l->arg13=32;
    for (unsigned j=14;j<23;j++) ((uint8_t *)l)[j]=0;
}
static void long_action(const LongEntry *e,unsigned row) {
    unsigned flag=0;uint8_t *g=stock_game;
    switch(e->type) {
    case 15:g[3033]=(uint8_t)!g[3033];return;
    case 20:case 21:case 22:case 23:case 30:break;
    case 27:
        if(!g[3058]) {g[3058]=1;if(g[3122]==1)special_lane();}
        break;
    case 31:
        for(unsigned i=0;i<6;i++) if(lanes()[i].type==11 || lanes()[i].type==31 || lanes()[i].type==34) {
            profile_lane_reset_native(i);flag=2;
        }
        break;
    case 32:case 36:
        if(g[3058]){g[3058]=0;return;}
        g[3058]=1;if(g[3122]!=1)return;
        (void)profile_lane_allocate_native(row,0);
        *(uint16_t *)(g+3060)=(uint16_t)e->x*8;
        *(uint16_t *)(g+3062)=(uint16_t)e->y*8;
        return;
    case 33: {
        for(unsigned i=0;i<6;i++)
            if(lanes()[i].type==33 && (int32_t)lanes()[i].source==(int32_t)(int8_t)e->id)return;
        unsigned i=profile_lane_allocate_native(row,0);
        if(i<6) {
            Lane *l=&lanes()[i];if(l->arg14<=4)l->arg14=5;
            unsigned duration=l->arg14-3;
            l->delta_x=(int16_t)((int32_t)(int8_t)l->arg12*32/(int32_t)duration);
            l->delta_y=(int16_t)((int32_t)(int8_t)l->arg13*32/(int32_t)duration);
        }
        return;}
    case 35:
        for(unsigned i=0;i<6;i++)if(lanes()[i].type==35){profile_lane_reset_native(i);flag=2;}
        break;
    default:return;
    }
    (void)profile_lane_allocate_native(row,flag);
}
void profile_action_native(int32_t source) {
    const ShortEntry *shorts=(const ShortEntry *)(stock_config+376);
    const LongEntry *longs=(const LongEntry *)(stock_config+256);
    for(unsigned row=0;row<60;row++) {
        const ShortEntry *e=&shorts[row];
        if((int8_t)e->id!=source)continue;
        if((int8_t)e->type<1)return;
        switch(e->type) {
        case 1:case 2:case 5:case 7:profile_short_allocate_native(row,0);break;
        case 3: {
            unsigned found=0;
            for(unsigned i=0;i<6;i++)if(replaceable(lanes()[i].type)){found=1;break;}
            profile_short_allocate_native(row,found?8:0);if(found)return;break;}
        case 4:short_replace(e);break;
        case 51:stock_game[3130]=18;break;
        case 40:case 41:case 42:short_step(e,row);break;
        default:break;
        }
    }
    for(unsigned row=0;row<15;row++) {
        const LongEntry *e=&longs[row];
        if((int8_t)e->id!=source)continue;
        if((int8_t)e->type<1)return;
        long_action(e,row);
    }
}
