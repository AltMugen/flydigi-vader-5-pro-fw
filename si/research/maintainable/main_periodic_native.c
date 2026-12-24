/* One bounded software tail of user_main (original 1e0a938..1e0ac2a).
 * Does not execute task wait, ADC, radio, GPIO, or actual gamepad/LED work.
 * Peripheral/SDK calls are external observable boundaries in tests. */
#include <stdint.h>
extern uint8_t stock_game[];
extern volatile uint32_t stock_charge_gpio;
extern void stock_indicator_probe(void),stock_discovery_restart(void),stock_disconnect(void),stock_connect_peer(const uint8_t*,unsigned);
static inline uint32_t *flags(void){return (uint32_t *)(stock_game+328);}
static void indicator_toggle(void){
    if(stock_game[55])stock_game[55]=0;
    else{stock_game[55]=1;stock_indicator_probe();}
}
void __attribute__((noinline)) main_indicator_native(void){
    uint8_t *g=stock_game;uint32_t pending=*(uint32_t *)(g+500);
    ++g[54];if(*flags()&(1u<<25))return;
    ++g[51];if(pending==7||(g[536]&1))return;
    if(!(*flags()&(1u<<13))){
        if(pending==2){
            if(g[516]&&g[53]!=2&&g[54]>=51){g[54]=0;g[55]=!g[55];}
        }else if(g[54]>g[107]){
            g[54]=0;
            if(g[92]!=18){indicator_toggle();return;}
            if(g[55]){
                g[50]>>=1;
                if(!g[50]){g[50]=2;g[55]=0;}
            }else{
                g[50]<<=1;
                if(g[50]==16){g[50]=4;g[55]=1;}
            }
        }
        return;
    }
    if(!g[516]){
        if(g[43]<16){
            if(g[22]>1){stock_indicator_probe();return;}
            if(g[54]>=26){g[54]=0;if(g[55]){g[55]=0;stock_indicator_probe();}else g[55]=1;}
        }else if(g[54]>=26){g[54]=0;indicator_toggle();}
    }else if(g[53]==2)stock_indicator_probe();
    else if(g[54]>=51){g[54]=0;indicator_toggle();}
}
void __attribute__((noinline)) main_reconnect_native(void){
    uint8_t *g=stock_game;uint16_t *ticks=(uint16_t *)(g+218);
    if(g[92]!=18||g[97]==1)return;
    switch(g[102]){
    case 1:
        if(*ticks&&!--*ticks){
            stock_disconnect();*flags()|=1u<<29;g[102]=0;g[104]=2;g[105]=39;return;
        }break;
    case 2:
        if(*ticks&&!--*ticks){
            stock_discovery_restart();g[102]=1;*ticks=0;
        }break;
    case 3:
        if(*ticks&&!--*ticks&&!(g[440]&1)){
            stock_disconnect();*flags()|=1u<<29;g[104]=1;g[102]=0;g[105]=39;return;
        }break;
    default:break;
    }
    if(g[105]&&!--g[105]){
        if(g[104]==2){
            *(uint32_t *)(g+360)|=1u<<16;
            uint8_t peer[6];for(unsigned j=0;j<6;j++)peer[j]=g[631-j];
            stock_connect_peer(peer,1000);g[102]=2;*ticks=150;
        }else{stock_discovery_restart();g[102]=1;*ticks=400;}
    }
}
void __attribute__((noinline)) main_charge_native(void){
    uint8_t *g=stock_game;if(!g[516]){g[53]=0;return;}
    if(!(stock_charge_gpio&256)){
        if(!g[52])g[53]=1;else --g[52];
    }else if(++g[52]>=10){g[52]=10;g[53]=2;}
}
void __attribute__((noinline)) main_slow_native(void){
    uint8_t *g=stock_game;if(++g[56]<10)return;g[56]=0;
    ++*(uint16_t *)(g+138);uint16_t *counter=(uint16_t *)(g+158);++*counter;
    uint32_t pending=*(uint32_t *)(g+500);
    if(pending==2){
        unsigned limit=g[512]?600:0;if(*counter>limit)*counter=(uint16_t)(limit|1);
    }else if(pending==4){
        if(g[440]||g[99]){*counter=0;g[512]=1;}
        else if(g[512]&&*counter<=600&&*counter%100==0&&!(*flags()&(1u<<19))&&g[92]!=20)stock_discovery_restart();
    }
}
void main_periodic_tail_native(void){
    main_indicator_native();main_reconnect_native();main_charge_native();main_slow_native();
}
