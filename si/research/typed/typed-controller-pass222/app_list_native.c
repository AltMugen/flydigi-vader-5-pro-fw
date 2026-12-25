/* Diagnostic-only software queue/report preparation. External callbacks,
 * allocation and device transport are explicit boundaries, never executed. */
#include <stdint.h>
extern uint8_t game[];
extern void local_irq_disable_native(void),local_irq_enable_native(void);
extern unsigned native_link_queued_bytes(const uint8_t *record);
static inline __attribute__((always_inline)) uint16_t get16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static inline __attribute__((always_inline)) void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline __attribute__((always_inline)) uint32_t get32(const uint8_t *p){return *(const uint32_t*)p;}
static inline __attribute__((always_inline)) void put32(uint8_t *p,uint32_t v){*(uint32_t*)p=v;}
static inline __attribute__((always_inline)) uint8_t *next(uint8_t *p){return *(uint8_t**)p;}
/* 256/257/258 indicate exact original boundaries (cleanup/check/flush). */
unsigned native_app_report_prepare(const uint8_t *record,uint8_t *out){
    put32(game+2032,0);put16(game+1974,0);
    if(game[1971])return 256;
    if(!game[1968]){put16(game+1972,0);return 0;}
    if(!record[6])put16(game+1972,0);
    else if(!game[1973]){
        int32_t bytes=(int32_t)native_link_queued_bytes(record);
        if(bytes>2047)game[1972]=0;
        else if(game[1972]<=7)return 257;
    }
    if(game[1973]==2){
        unsigned sum=0;uint16_t id=get16(record+14);local_irq_disable_native();
        if(game[3147]==2){uint8_t *head=game+3260;for(uint8_t *p=next(head);p!=head;p=next(p))if(p[10]==2&&get16(p+34)==id)sum+=get16(p+32);}
        local_irq_enable_native();
        if(game[3147]==2&&(int32_t)sum>=4096)put16(game+1972,264);
        else{game[1972]--;if(!game[1972])game[1973]=0;}
    }
    if(game[1973]==1){game[1970]=255;put32(game+2036,0);return 258;}
    put32(out,get32(game+2036));unsigned count=game[1970];if(!count)return 4;out[4]=1;out[5]=(uint8_t)count;if(count>11)return 8;for(unsigned i=0;i<count;i++)put32(out+8+4*i,get32(game+1984+4*i));return 8+4*count;
}
void native_app_empty_mark(void){if(!game[3163]){uint8_t *link=*(uint8_t**)(game+3276);uint8_t *owner=*(uint8_t**)(link+116);uint8_t *head=owner+232;if(next(head)==head)game[3163]=1;}}
void native_list_join(uint8_t *next_node,uint8_t *prev_node){*(uint8_t**)(next_node+4)=prev_node;*(uint8_t**)prev_node=next_node;}
void native_list_append(uint8_t *node,uint8_t *head){uint8_t *tail=*(uint8_t**)(head+4);*(uint8_t**)(head+4)=node;*(uint8_t**)node=head;*(uint8_t**)(node+4)=tail;*(uint8_t**)tail=node;}
/* Scope after finite list walk, before allocator. This source returns an
 * explicit diagnostic marker rather than executing the allocator path. */
unsigned native_app_list_prepare(const uint8_t *link,uint8_t *request){
    game[1970]=0;native_app_empty_mark();uint8_t *head=game+3260,*items=request+8;
    for(uint8_t *p=next(head);p!=head;){uint8_t *following=next(p);unsigned f=p[16],count=request[0],value=get32(p+20);
        if(!(f&1)){
            p[16]=(uint8_t)(f|1);
            if(!count){if(request[1])p[16]|=3;else{p[16]&=~1u;return 256;}}
            else if(value==get32(items+4)){put32(game+2036,get32(items+8));request[0]--;p[16]&=~2u;items+=12;}
            else{unsigned i=1;while(i<count&&get32(items+12*i+4)!=value)i++;
                if(i==count)p[16]|=3;
                else{put32(game+2036,get32(items+12*i+8));for(unsigned j=0;j<i;j++){unsigned k=game[1970];if(k>11)return 256;game[1970]=(uint8_t)(k+1);put32(game+1984+4*k,get32(items+12*j+4));}request[0]=(uint8_t)(count-i-1);items+=12*(i+1);}
            }
        }else{
            uint32_t cutoff=get32(request+4);if(cutoff&&get32(p+24)<=cutoff){
                if(get32(p+24)==cutoff&&get16(request+2)<get16(p+8))put16(p+18,get16(request+2));
                else{p[16]&=~2u;native_list_join(following,*(uint8_t**)(p+4));uint8_t *owner=*(uint8_t*const*)(link+116);native_list_append(p,owner+232);if(game[3163]==1)game[3163]=2;}
            }else if(count&&value==get32(items+4)){p[16]&=~2u;put32(game+2036,get32(items+8));request[0]--;items+=12;}
        }
        p=following;
    }
    return 256;
}
