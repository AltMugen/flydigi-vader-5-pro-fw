/* Diagnostic natural C: the three native analog lane update routines.
 * Valid caller supplies lane 0..5 and axis 0..2. Synthetic RAM only. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
extern void profile_lane_reset_native(unsigned);
extern unsigned profile_source_native(int32_t),profile_bank_native(unsigned);
extern unsigned profile_limit_native(int32_t,int32_t,int8_t*,int8_t*);
extern int16_t analog_magnitude_native(int16_t,int16_t);
typedef struct {
 uint8_t active,status,source,type;
 uint16_t x,y,tx,ty;
 uint8_t sx,sy,arg14,threshold;
 int16_t dx,dy;
 uint16_t count;
 uint8_t delay,engaged,state24,held_x,held_y,held_m,followed,field29,tail[6];
} Lane;
_Static_assert(sizeof(Lane)==36 && offsetof(Lane,followed)==28,"lane ABI");
static inline Lane *lane(unsigned i){return (Lane*)(stock_game+3636)+i;}
static inline int32_t axis_value(unsigned base,unsigned ax){return (int8_t)stock_game[base+ax];}
static inline uint8_t *entry(unsigned ax){return stock_config+229+9*ax;}
static inline void advance(Lane*l){if(l->count<255)++l->count;}
void profile_follow_native(unsigned i,unsigned axis){
 Lane*l=lane(i);uint8_t*g=stock_game,*e=entry(axis);
 if(!g[3010+axis]){profile_lane_reset_native(i);return;}
 int32_t x=axis_value(3001,axis),y=axis_value(3004,axis),m=axis_value(3007,axis);
 if(!l->active&&l->delay){
  --l->delay;if(m>=116){l->delay=0;l->active=1;}
  l->x=(uint16_t)(x*l->sx/4+l->tx);l->y=(uint16_t)(y*l->sy/4+l->ty);return;
 }
 if(!e[6]){
  unsigned boundary=e[5]>=2?e[5]-1:1;
  int32_t lim=l->count<boundary?2:l->count<boundary+1?16:127;
  if(m>lim){x=x*lim/m;y=y*lim/m;}
 }
 if(m>=e[8]||!l->followed){
  if(m>=e[8])l->followed=1;
  int32_t id=(int8_t)g[3064];
  int32_t div=(id>=0&&(g[3123]==1?profile_bank_native((unsigned)id):profile_source_native(id))==1)?12:4;
  l->x=(uint16_t)(((int16_t)(x*l->sx/div+l->tx)+(int16_t)l->x)/2);
  l->y=(uint16_t)(((int16_t)(y*l->sy/div+l->ty)+(int16_t)l->y)/2);
 }
 l->active=1;
 if(!axis&&g[3130]){l->active=(uint8_t)(g[3130]-7)<6;--g[3130];}
 advance(l);
}
void profile_ease_native(unsigned i,unsigned axis){
 Lane*l=lane(i);uint8_t*g=stock_game;
 if(!g[3010+axis]){profile_lane_reset_native(i);return;}
 if(!l->active){
  if(l->delay){--l->delay;return;}
  l->active=1;l->count=0;l->x=l->tx;l->y=l->ty;return;
 }
 int32_t x=axis_value(3001,axis),y=axis_value(3004,axis),m=axis_value(3007,axis);
 int32_t lim=l->count==0?0:l->count==1?2:l->count==2?4:127;
 if(m>lim){x=x*lim/m;y=y*lim/m;}
 else if(m<=114&&m<analog_magnitude_native(l->dx,l->dy)){x=(l->dx*9+x)/10;y=(l->dy*9+y)/10;}
 l->x=(uint16_t)(x*l->sx/4+l->tx);l->y=(uint16_t)(y*l->sy/4+l->ty);
 l->dx=(int16_t)x;l->dy=(int16_t)y;l->active=1;advance(l);
}
void profile_trigger_native(unsigned i,unsigned invert,unsigned axis){
 Lane*l=lane(i);uint8_t*g=stock_game,*e=entry(axis);
 if(l->delay){--l->delay;return;}
 unsigned down=profile_source_native((int8_t)l->source)==1;
 int8_t x=0,y=0,m=0;
 if(down){
  if(!l->engaged){
   if(l->type==24&&l->threshold){
    if(l->threshold<30)l->threshold=30;else if(l->threshold>120)l->threshold=120;
    l->engaged=axis_value(2998,axis)>l->threshold;
    if(l->count>30)l->engaged=1;
   }else if(axis_value(3007,axis)>0)l->engaged=1;
  }
  if(l->engaged==1&&(e[0]!=14||e[8])){
   x=(int8_t)axis_value(2992,axis);y=(int8_t)axis_value(2995,axis);m=(int8_t)axis_value(2998,axis);
  }
  if(invert==1){x=(int8_t)-x;y=(int8_t)-y;}
  l->held_x=(uint8_t)x;l->held_y=(uint8_t)y;l->held_m=(uint8_t)m;
 }else{
  x=(int8_t)l->held_x;y=(int8_t)l->held_y;m=(int8_t)l->held_m;
  if(m<=29){profile_lane_reset_native(i);return;}
 }
 if(!profile_limit_native(l->count,m,&x,&y)){
  if(!down){profile_lane_reset_native(i);return;}
  if(m<=114&&m<analog_magnitude_native(l->dx,l->dy)){x=(int8_t)((l->dx*5+x)/6);y=(int8_t)((l->dy*5+y)/6);}
  l->dx=x;l->dy=y;
 }
 unsigned sx=l->sx,sy=l->sy;
 for(unsigned j=0;j<3;j++)if(profile_source_native((int8_t)g[3124+2*j])==1){
  sx=sx*g[3125+2*j]>>8;sy=sy*g[3125+2*j]>>8;break;
 }
 l->x=(uint16_t)(x*(int32_t)sx/4+l->tx);l->y=(uint16_t)(y*(int32_t)sy/4+l->ty);
 l->active=1;advance(l);
}
