/* Native C of the mapped-profile lane allocation/reset/step helpers.
 * Valid caller domain: lane0..5, entry0..14, step byte0..255, nonzero
 * duration for type2. Adjustment callback is a typed synthetic boundary.
 * No active profile changes on real hardware. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
typedef struct {
    uint8_t field0,status1,source,type;
    uint16_t x,y,target_x,target_y;
    uint8_t arg12,arg13,arg14,step_type;
    int16_t delta_x,delta_y;
    uint16_t counter;
    uint8_t state22,state23,state24,field25,field26,field27,field28,field29;
    uint8_t arg30,field31,arg32,arg33,field34,field35;
} Lane;
typedef struct {uint8_t type,x,y;int8_t dx,dy;uint8_t duration,arg6,arg7;} Step;
typedef struct {uint8_t id,type,x,y,arg12,arg13,arg14,step_type;} LongEntry;
_Static_assert(sizeof(Lane)==36 && offsetof(Lane,delta_x)==16 && offsetof(Lane,arg30)==30,"stock lane ABI");
_Static_assert(sizeof(Step)==8 && sizeof(LongEntry)==8,"stock record ABI");
typedef unsigned (*Adjustment)(int8_t *,unsigned);
static inline Lane *lanes(void) {return (Lane *)(stock_game+3636);}
void __attribute__((noinline)) profile_lane_reset_native(unsigned index) {
    if (index>5) return;
    Lane *lane=&lanes()[index];
    lane->field0=0;lane->type=255;lane->source=255;lane->status1=1;
}
void profile_lane_step_native(unsigned index,unsigned step) {
    if ((uint8_t)step>=60) {profile_lane_reset_native(index);return;}
    Lane *lane=&lanes()[index];
    const Step *s=(const Step *)(stock_config+616)+step;
    lane->step_type=s->type;
    lane->x=lane->target_x=(uint16_t)s->x*32u;
    lane->y=lane->target_y=(uint16_t)s->y*32u;
    lane->arg12=(uint8_t)s->dx;lane->arg13=(uint8_t)s->dy;
    lane->arg33=s->arg6;lane->arg32=s->duration;lane->arg30=s->arg7;
    lane->field0=0;lane->counter=0;lane->state22=lane->state23=0;
    lane->delta_x=lane->delta_y=0;
    if (s->type==2) {
        lane->delta_x=(int16_t)((int32_t)s->dx*32/s->duration);
        lane->delta_y=(int16_t)((int32_t)s->dy*32/s->duration);
    }
}
unsigned profile_lane_allocate_native(unsigned entry,unsigned flag) {
    unsigned i;
    i=0;
    while (i<6 && ((int8_t)lanes()[i].type>=0 || lanes()[i].status1)) ++i;
    if (i==6) return i;
    Lane *lane=&lanes()[i];
    const LongEntry *e=(const LongEntry *)(stock_config+256)+entry;
    lane->field0=0;lane->type=e->type;lane->source=e->id;
    lane->x=(uint16_t)e->x*32;lane->y=(uint16_t)e->y*32;
    int8_t adjust[2];
    Adjustment callback=*(Adjustment *)(stock_game+272);
    (void)callback(adjust,2);
    lane->x=(uint16_t)(lane->x+adjust[0]/8);lane->y=(uint16_t)(lane->y+adjust[1]/8);
    lane->target_x=lane->x;lane->target_y=lane->y;
    lane->arg12=e->arg12;lane->arg13=e->arg13;lane->arg14=e->arg14;lane->step_type=e->step_type;
    lane->delta_x=lane->delta_y=0;lane->counter=0;
    lane->state22=(uint8_t)flag;lane->state23=lane->state24=0;
    return i;
}
