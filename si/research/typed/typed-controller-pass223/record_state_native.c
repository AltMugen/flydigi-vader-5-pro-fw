#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern uint8_t record_config[];
extern const uint16_t record_intervals[];
/* Synthetic bounded volatile-record decode only: caller selects supported
 * cases; no callbacks, allocation, persistence or transport are executed. */
void natural_record_decode(uint8_t *state,const uint8_t *frame,uint8_t *kind,uint8_t *sub,uint8_t *result){
 const uint8_t *p=frame+32;
 *kind=p[0]&254; state[0]=p[0]&1;
 switch(*kind){
 case 0:case 248:return;
 case 252:*sub=p[1];return;
 case 254:
  *sub=p[1];
  if(p[1]==1||p[1]==2)*result=p[3];
  if(p[1]==4&&p[2]&&(state[80]&1))memcpy(state+90+8*p[2],p+4,8);
  return;
 case 6:case 8:*sub=p[1]*2;return;
 case 66:case 68:{uint8_t *link=*(uint8_t **)(state+116);link[44]|=*kind==66?2:1;return;}
 case 80:memcpy(state+90,p+1,8);return;
 case 86:{uint8_t *record=*(uint8_t **)(state+124);state[40]=10;state[77]=0;record[6]=p[1];record[8]=p[2];record[9]=p[3];record[10]=p[4];record[12]=record[13]=p[5];record[14]=p[6];uint16_t v=record_intervals[p[5]];memcpy(record+16,&v,2);memcpy(record+18,&v,2);return;}
 case 126:case 128:{uint8_t *record=*(uint8_t **)(state+136);memcpy(record+(*kind==126?176:160),p+1,16);if(*kind==126)record[195]|=16;return;}
 default:return;
 }
}
/* No-input-event state dispatcher subset. Unknown/non-RAM operations are
 * excluded before entry by the verification fixture. */
uint32_t natural_idle_state(uint8_t *state,const uint32_t *event){
 switch(state[40]){
 case 0: if(state[41]==26&&event[0]==1035){state[40]=1;state[41]=34;memcpy(state+58,event+1,16);return 2;}break;
 case 10:break;
 default:break;
 }
 return 0;
}
