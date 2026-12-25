/* Native software-only 20-sample measurement history, from established
 * stock IRQ live frame after sample acquisition and before re-enable. No
 * hardware acquisition, IRQ or physical calibration. Explicit policy intent. */
#include <stdint.h>
extern uint8_t stock_game[];
extern void stock_recalibrate(void);
void clock_measure_sample_native(unsigned sample){
    if(!sample)return;
    uint8_t*g=stock_game;uint32_t*hist=(uint32_t*)(g+3284);
    /* Valid original domain: g[548] nonzero for nonzero sample. */
    if(hist[0]){for(unsigned i=0;i<19;++i)hist[i]=hist[i+1];hist[19]=sample;}
    else for(unsigned i=0;i<20;++i)hist[i]=sample;
    uint32_t sum=0;for(unsigned i=0;i<20;++i)sum+=hist[i];*(uint32_t*)(g+552)=sum/20u;
    if(g[79]<=19&&*(uint32_t*)(g+560))if(++g[79]==20){g[79]=255;stock_recalibrate();*(uint32_t*)(g+560)=0;}
}
