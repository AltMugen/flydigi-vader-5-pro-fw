#include <stdint.h>
extern uint8_t game[],board_state[];
extern int32_t timer_clock;
extern const uint32_t timer_dividers[16];
static inline __attribute__((always_inline)) unsigned le16(const uint8_t *p){return (unsigned)p[0]+((unsigned)p[1]<<8);}
static inline __attribute__((always_inline)) void put16(uint8_t *p,unsigned v){p[0]=v;p[1]=v>>8;}
/* The actual stock fixed string comparison selects 'timer' against itself,
 * and hence the clock at 72108. Stop before programming any register. */
unsigned native_board_timer_plan(void){unsigned i=0,ratio=0,control=9;
 while(i<16){ratio=((uint32_t)(timer_clock/1000)<<1)/timer_dividers[i];if(ratio-257u<=32509u)break;++i;control+=16;}
 *(uint32_t *)(game+972)=i;*(uint32_t *)(game+976)=ratio;return control;
}
unsigned native_board_config_prefix(uint8_t *configuration){*(uint8_t **)(game+756)=configuration;if(!configuration)return 0;game[516]=0;return 1;}
/* Already-sampled GPIO state, no physical acquisition or timer call. */
unsigned native_board_debounce(unsigned state){uint8_t *g=game;
 if(state==0){g[348]=g[516]=0;*(uint32_t *)(g+164)=0;unsigned v=le16(g+162);unsigned limit=le16(*(uint8_t **)(g+756)+6)+10u;if(v<limit){put16(g+162,v+1);return 0;}g[760]=0;put16(g+162,0);return 1;}
 if(state==1){put16(g+162,0);put16(g+164,0);unsigned v=le16(g+166);if(v<=49){put16(g+166,v+1);return 0;}g[348]=g[516]=g[760]=1;put16(g+166,0);return 2;}
 put16(g+166,0);put16(g+162,0);unsigned v=le16(g+164);if(v<=49){put16(g+164,v+1);return 0;}g[760]=1;g[348]=g[516]=0;put16(g+164,0);return 3;
}
void native_board_tick_tail(void){uint32_t *a=(uint32_t *)(game+388),*b=(uint32_t *)(game+392),*c=(uint32_t *)(game+396);if(*a)--*a;if(*c%5u==0)++*b;if(*c==500)*c=0;}
unsigned native_board_threshold(void){unsigned bank=(game[5365]>>1)&1;const uint32_t *t=(const uint32_t *)(game+5000+12*bank);return *(uint32_t *)(game+5360)>t[0]+(t[1]*game[5364])/100u;}
/* Pure finite callback list inspection. No callback executed; return marker
 * indicates which phase would require the first external operation. */
unsigned native_board_callback_scope(void){board_state[44]=0;for(unsigned phase=0;phase<2;++phase)for(uint8_t *p=*(uint8_t **)board_state;p!=board_state;p=*(uint8_t **)p){uint8_t *record=*(uint8_t **)(p+12);if(record&&*(uint32_t *)(record+16+4*phase))return phase+1;}return 0;}
