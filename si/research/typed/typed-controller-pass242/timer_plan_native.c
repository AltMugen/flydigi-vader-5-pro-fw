#include <stdint.h>
extern uint8_t board_config[],timer_a[],timer_b[],error_state[];
/* Diagnostic intended operations only. No timer changes are performed. */
unsigned native_timer_plan_scope(unsigned flags){
 board_config[146]=(board_config[146]&~0x38u)|((flags<<3)&0x38);
 if(!(flags&1))return 1;
 if(!(flags&2))return 2;
 return 3;
}
unsigned native_timer_plan_second_gate(unsigned flags){if(!(flags&2))return 2;return flags&0xffffff01u?3:4;}
unsigned native_timer_plan_first(uint32_t *intent){
 unsigned timer=*(uint32_t *)(timer_a+4);if(timer){intent[0]=(uint16_t)timer;return 1;}
 *(uint32_t *)timer_a=0;intent[0]=(uintptr_t)timer_a;intent[1]=31584436;intent[2]=10;return 2;
}
unsigned native_timer_plan_first_after(uint32_t result,unsigned gate){*(uint32_t *)(timer_a+4)=result;return gate?1:0;}
unsigned native_timer_plan_last(uint32_t *intent){
 unsigned timer=*(uint32_t *)(timer_b+4);if(timer){intent[0]=(uint16_t)timer;return 1;}
 *(uint32_t *)timer_b=0;intent[0]=(uintptr_t)timer_b;intent[1]=31584396;intent[2]=300;return 2;
}
void native_timer_plan_last_after(uint32_t result){*(uint32_t *)(timer_b+4)=result;}
unsigned native_error_route_scope(unsigned code,int status,uint32_t *intent){
 if(error_state[6]){
  if(status==-35){intent[0]=code;return 1;}
  return 0;
 }
 if(status==-35){intent[0]=code;return 2;}
 if(status!=-22)return 0;
 intent[0]=3;intent[1]=31540894;intent[2]=253;intent[3]=0;intent[4]=code;intent[5]=1;intent[6]=0;return 3;
}
unsigned native_error_route_after(unsigned code,unsigned prior_a,uint32_t *intent){
 if(prior_a){error_state[6]=0;intent[0]=7;intent[1]=31540624;intent[2]=4;intent[3]=code;return 1;}
 intent[0]=3;intent[1]=31540894;intent[2]=4;intent[3]=0;intent[4]=code;intent[5]=1;intent[6]=0;return 2;
}
