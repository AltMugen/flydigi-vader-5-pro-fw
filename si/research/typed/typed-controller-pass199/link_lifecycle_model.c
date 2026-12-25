#include "si/link_task.h"
#include <string.h>
typedef struct { unsigned *trace,used,delay; } Trace;
static unsigned stop(void *p,uint8_t id){Trace*t=p;t->trace[t->used++]=1;t->trace[t->used++]=id;return t->delay;}
static void start(void *p,uint8_t id){Trace*t=p;t->trace[t->used++]=2;t->trace[t->used++]=id;}
static void reset(void *p,uint8_t timer,unsigned delay){Trace*t=p;t->trace[t->used++]=3;t->trace[t->used++]=timer;t->trace[t->used++]=delay;}
static void set(void *p,uint8_t timer,uint16_t slots){Trace*t=p;t->trace[t->used++]=4;t->trace[t->used++]=timer;t->trace[t->used++]=slots;}
unsigned model(uint8_t*data,uint8_t*state,unsigned*trace,unsigned delay,unsigned forced,unsigned op,unsigned*ret){
 SiLinkScheduler s={.count=state[0],.timer=state[1],.current=state[2]};memcpy(s.order,state+3,8);memcpy(s.task,data,sizeof s.task);
 Trace t={trace,0,delay};SiLinkHooks h={.ctx=&t,.stop=stop,.start=start,.timer_reset=reset,.timer_set=set};*ret=0;
 if(op)*ret=si_link_task_switch(&s,forced,h);else si_link_task_schedule(&s,forced,h);
 memcpy(data,s.task,sizeof s.task);state[2]=s.current;memcpy(state+3,s.order,8);return t.used;
}
static void irq(void*p,bool enabled){Trace*t=p;t->trace[t->used++]=enabled?6:5;}
static uint8_t allocate(void*p){Trace*t=p;t->trace[t->used++]=7;return 37;}
static void release(void*p,uint8_t timer){Trace*t=p;t->trace[t->used++]=8;t->trace[t->used++]=timer;}
unsigned lifecycle_model(uint8_t*data,uint8_t*state,unsigned*trace,unsigned delay,unsigned task,unsigned op,unsigned*ret){
 SiLinkScheduler s={.count=state[0],.timer=state[1],.current=state[2]};memcpy(s.order,state+3,8);memcpy(s.task,data,sizeof s.task);
 Trace t={trace,0,delay};SiLinkHooks h={&t,stop,start,reset,set,irq,allocate,release};*ret=1;
 if(op==2)irq(&t,false);if(op)*ret=si_link_task_add(&s,task,h);else si_link_task_remove(&s,task,h);if(op==2)irq(&t,true);
 memcpy(data,s.task,sizeof s.task);state[0]=s.count;state[1]=s.timer;state[2]=s.current;memcpy(state+3,s.order,8);return t.used;
}
