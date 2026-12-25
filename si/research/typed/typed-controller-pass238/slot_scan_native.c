#include <stdint.h>
extern uint8_t pool_state[];
/* RAM-only scan, explicitly stop before hardware-related second stage. */
unsigned native_slot_scan_scope(uint32_t *intent){
 if(!pool_state[8512])return 0xffffffffu;
 unsigned max=0,flag=0;
 for(unsigned i=0;i<2;++i){
  if(!((uint16_t *)pool_state)[i])continue;
  const uint8_t *p=*(const uint8_t **)(pool_state+16+28*i);unsigned v=p[591];
  if(v>63)return 0;
  if(v&32)flag=21930;
  v&=31;if(v>max)max=v;
 }
 intent[0]=max;intent[1]=flag;return 1;
}
unsigned native_slot_scan_tail(uint8_t *record,unsigned distance,unsigned max,unsigned flag){
 if(distance==UINT32_MAX)return UINT32_MAX;
 if(flag){if(max==30&&distance>=3&&distance<=13)return 1;return flag;}
 if(max==30&&distance<=13)record[591]=(record[591]&63)|64;else return 2;
 return 0;
}
