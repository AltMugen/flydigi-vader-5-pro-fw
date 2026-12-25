#include "si/link_task.h"
#include <string.h>
unsigned link_model(uint8_t *data,const uint8_t *order,unsigned n,unsigned id){
 SiLinkScheduler s={.count=n};memcpy(s.order,order,n);memcpy(s.task,data,sizeof s.task);
 unsigned ok=si_link_task_intervals(&s,id);memcpy(data,s.task,sizeof s.task);return ok;
}
