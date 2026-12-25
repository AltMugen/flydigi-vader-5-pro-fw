#include <stdint.h>
void native_field_mac(uint32_t a,uint32_t b,uint32_t *low,uint32_t *high,uint32_t *top){uint64_t x=(uint64_t)a*b,y=((uint64_t)*high<<32)|*low;uint64_t z=x+y;*top+=z<y;*high=(uint32_t)(z>>32);*low=(uint32_t)z;}
