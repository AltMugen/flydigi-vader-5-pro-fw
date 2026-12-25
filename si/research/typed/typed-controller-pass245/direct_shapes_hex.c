#include <stdint.h>
extern uint8_t hex_output[];
extern int8_t native_nibble_ascii(int n);
void native_hex_reverse_display(const uint8_t *p){uint8_t *o=hex_output;int i=5;while(i+1>=1){uint8_t v=p[i];o[0]=native_nibble_ascii(v>>4);o[1]=native_nibble_ascii(v&15);o[2]=':';o+=3;i--;}}
