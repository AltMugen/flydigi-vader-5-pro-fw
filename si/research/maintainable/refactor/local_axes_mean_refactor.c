/* Local four-axis tick. All inputs are existing SI RAM, not an ADC read.
 * Intermediate scaling retained in volatile output because min/max tracking
 * is part of stock observable state; transient store order is not proven. */
#include <stdint.h>
extern uint8_t stock_game[];
extern unsigned companion_lx(void),companion_ly(void),companion_rx(void),companion_ry(void);
static inline volatile uint16_t *half(unsigned off) {return (volatile uint16_t *)(stock_game+off);}
static inline volatile uint8_t *byte(unsigned off) {return stock_game+off;}
unsigned __attribute__((noinline)) axis_mean_native(const volatile int16_t *samples) {
    int32_t sum=(int32_t)samples[0]+samples[1]+samples[2]+samples[3];
    return (uint16_t)(sum/4);
}
void __attribute__((noinline)) axis_sample_native(void) {
    unsigned index=*byte(16);
    volatile uint16_t *out=half(650),*samples=half(1152);
    for (unsigned i=0;i<4;i++) out[i]=1024;
    for (unsigned i=0;i<4;i++) samples[4*i+index]=1024;
    for (unsigned i=0;i<4;i++) out[i]=(uint16_t)axis_mean_native((volatile int16_t *)(samples+4*i));
    *byte(16)=(uint8_t)((index+1)&3);
}
static uint16_t scale(unsigned index,unsigned locked) {
    volatile uint16_t *out=half(650),*center=half(658),*min=half(666),*max=half(674);
    unsigned value=out[index],middle=center[index],high=middle+160;
    int32_t low=(int32_t)middle-160;
    if (value>high) {
        unsigned limit=max[index];
        if (value>=limit+512) {
            if (!locked) max[index]=(uint16_t)(value-512);
            return 65535;
        }
        if (value>=limit) return 65535;
        unsigned delta=(value-high)*32767u/(limit-high);
        return (uint16_t)(32768u+(delta>32767?32767:delta));
    }
    if ((int32_t)value>=low) return 32768;
    unsigned limit=min[index];
    if (value+512<=limit) {
        if (!locked) min[index]=(uint16_t)(value+512);
        return 0;
    }
    if (value<=limit) return 0;
    unsigned delta=(unsigned)(low-(int32_t)value)*32767u/(unsigned)(low-(int32_t)limit);
    return (uint16_t)(32768u-(delta>32767?32767:delta));
}
void local_axes_tick_native(void) {
    volatile uint16_t *out=half(650),*center=half(658),*min=half(666),*max=half(674);
    if (*byte(14)<32) {
        ++*byte(14);
        if (!*byte(15)) {
            for (unsigned i=0;i<4;i++) center[i]=1024;
            for (unsigned i=0;i<4;i++)
                if ((uint16_t)(center[i]-2048u)>4096) center[i]=4096;
            for (unsigned i=0;i<4;i++) {min[i]=(uint16_t)(center[i]-1184u);max[i]=(uint16_t)(center[i]+1184u);}
        }
        axis_sample_native();
        for (unsigned i=0;i<4;i++) out[i]=32768;
        for (unsigned i=0;i<4;i++) *byte(17+i)=128;
        return;
    }
    axis_sample_native();
    unsigned locked=*byte(15);
    for (unsigned i=0;i<4;i++) out[i]=scale(i,locked);
    for (unsigned i=1;i<4;i+=2) if (out[i]!=32768) out[i]=(uint16_t)~out[i];
    /* The final stick values are provided by Main and override the local
     * scaling. Keep the prior min/max changes, not a bypass of the tick. */
    out[0]=(uint16_t)companion_lx();out[1]=(uint16_t)companion_ly();
    out[2]=(uint16_t)companion_rx();out[3]=(uint16_t)companion_ry();
    for (unsigned i=0;i<4;i++) *byte(17+i)=(uint8_t)(out[i]>>8);
}
