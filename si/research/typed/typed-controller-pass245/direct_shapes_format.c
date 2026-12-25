#include <stdint.h>
extern volatile uint32_t state_a,state_b,state_c,state_d;
unsigned native_state_class(void){if(state_a!=0)return 0;if(state_b!=0)return 0;uint32_t last=state_c;uint32_t end=state_d;return last==end-1u?2:1;}
int8_t native_nibble_ascii(int n){if(n<=9)return (int8_t)(n+48);int32_t t=(int32_t)((uint32_t)n-10u);int v=63;if(t<=5)v=n+55;return (int8_t)v;}
void native_reverse_bytes(uint8_t*p,unsigned n){if(n==0)return;unsigned j=n-1;unsigned cnt=n>>1;uint8_t*q=p;while(cnt){uint16_t k=(uint16_t)j;uint8_t a=*q,b=p[k];p[k]=a;*q++=b;j--;cnt--;}}
