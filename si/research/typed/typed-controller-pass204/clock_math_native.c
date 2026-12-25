/* Native software clock selection/divider arithmetic, RAM state only.
 * No PLL register programming, power, reset, IRQ or physical measurement. */
#include <stdint.h>
#include <stddef.h>
typedef struct {uint32_t pll_max,sys_max,peripheral_max,target,reserved;} ClockLimit;
_Static_assert(sizeof(ClockLimit)==20,"native clock table stride");
extern ClockLimit stock_clock_limits[4];
extern const uint8_t stock_clock_constants[];
extern uint8_t stock_voltage_gate,stock_voltage_index,stock_pll_source,stock_pll_index,stock_pll_div,stock_aux_div,stock_peripheral_div;
extern uint16_t stock_bus_div;
extern uint32_t stock_pll_choice,stock_pll_actual,stock_bus_actual,stock_peripheral_actual;
void clock_voltage_pre_native(unsigned requested){
    unsigned sel=3;if(stock_voltage_gate)for(unsigned i=0;i<4;++i)if(stock_clock_limits[i].sys_max>=requested){sel=i;break;}
    stock_voltage_index=(uint8_t)sel;
}
unsigned clock_pll_limit_native(unsigned requested){
    const ClockLimit*t=&stock_clock_limits[stock_voltage_index];if(t->pll_max<requested||t->sys_max<requested)return UINT32_MAX;
    unsigned v=t->target;if(v<requested)v=requested;if(v>t->pll_max)v=t->pll_max;
    /* Valid domain requested!=0; stock predicate chooses quotient direction. */
    return (v>=requested?v/requested:requested/v)*requested;
}
unsigned clock_pll_choose_native(unsigned requested){
    for(unsigned i=0;i<4;++i){unsigned f=((const uint32_t*)(stock_clock_constants+1296))[i];
        for(unsigned j=0;j<4;++j)for(unsigned k=0;k<4;++k){
            if(f/stock_clock_constants[68+j]/stock_clock_constants[72+k]==requested){stock_pll_source=i;stock_pll_index=4*j+k;stock_pll_choice=requested;return requested;}
        }}
    stock_pll_choice=UINT32_MAX;return UINT32_MAX;
}
__attribute__((noinline)) unsigned clock_divider_limit_native(unsigned f,unsigned cap,unsigned max){
    /* Valid fixture domain: if max=255 a terminating match exists. */
    unsigned i=0;for(;i<=max;++i)if(f/(i+1)<=cap)return i;return max+1;
}
__attribute__((noinline)) unsigned clock_sys_divider_native(unsigned f){return clock_divider_limit_native(f,stock_clock_limits[stock_voltage_index].sys_max,255);}
void clock_bus_dividers_native(unsigned pll,unsigned sys){
    const ClockLimit*t=&stock_clock_limits[stock_voltage_index];
    unsigned d=clock_divider_limit_native(pll,t->pll_max,7);stock_pll_div=d;pll/=d+1;stock_pll_actual=pll;
    d=clock_divider_limit_native(pll,t->target,255);stock_aux_div=d;
    unsigned raw=pll/sys,bus=(raw&255u)?(raw+255u)&255u:0;
    d=clock_sys_divider_native(pll);if(bus<=d)bus=d;stock_bus_div=(uint8_t)bus;pll/=bus+1;stock_bus_actual=pll;
    d=clock_divider_limit_native(pll,t->peripheral_max,7);stock_peripheral_div=d;stock_peripheral_actual=pll/(d+1);
}
unsigned lowpower_nk_native(unsigned x){for(unsigned i=15;i>1;--i)if(x>(1u<<(i-1u)))return i;return x>1u;}
