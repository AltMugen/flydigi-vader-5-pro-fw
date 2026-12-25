#include <stdint.h>
extern uint32_t state_a,state_b,state_c,state_d;
unsigned native_state_class(void){if(state_a||state_b)return 0;return state_c==state_d-1u?2:1;}
extern uint8_t hex_output[];
int8_t native_nibble_ascii(int n){return (int8_t)(n<=9?n+48:n<=15?n+55:63);}
void native_hex_reverse_display(const uint8_t*p){uint8_t *o=hex_output;for(int i=5;i>=0;i--){uint8_t v=p[i];o[0]=native_nibble_ascii(v>>4);o[1]=native_nibble_ascii(v&15);o[2]=':';o+=3;}}
void native_reverse_bytes(uint8_t*p,unsigned n){for(unsigned i=0;i<n/2;i++){uint8_t v=p[i];p[i]=p[(uint16_t)(n-1-i)];p[(uint16_t)(n-1-i)]=v;}}
