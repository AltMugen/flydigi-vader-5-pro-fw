/* Pure software calibration guard and conversion. Fixed globals in RAM
 * correspond to actual stock records, not hardware registers. */
#include <stdint.h>
extern volatile unsigned char calibration_base[];
extern volatile unsigned char clock_state[];
unsigned calibration_above_threshold(void){
    volatile unsigned char *config=calibration_base+5360;
    unsigned index=(config[5]>>1)&1u;
    volatile uint32_t *threshold=(volatile uint32_t *)(calibration_base+5000+12*index);
    unsigned limit=threshold[0]+(threshold[1]*config[4])/100u;
    return *(volatile uint32_t*)config>limit;
}
uint64_t clock_ceil_units(uint32_t input){
    uint64_t value=(uint64_t)*(volatile uint32_t*)(clock_state+328)*input;
    /* Long division: 32-bit remainder never exceeds 2 million. */
    uint64_t quotient=0;
    uint32_t remainder=0;
    for(unsigned i=64;i>0;--i){
        remainder=(remainder<<1)|(unsigned)((value>>(i-1))&1);
        quotient<<=1;
        if(remainder>=1000000u){remainder-=1000000u;quotient|=1;}
    }
    return quotient+(remainder!=0);
}
