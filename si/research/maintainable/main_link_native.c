/* Natural link reset and pairing-record composition. External writes,
 * delays and RTOS post are observed only in an inert synthetic oracle. */
#include <stdint.h>
extern uint8_t stock_game[];
extern const uint8_t stock_link_channel[];
extern int stock_config_write(unsigned,const void *,unsigned);
extern void stock_delay(unsigned),stock_event_post(const void*,unsigned,unsigned,unsigned);
extern void *stock_memcpy(void*,const void*,unsigned);
void __attribute__((noinline)) main_link_event_native(void){
    stock_event_post(stock_link_channel,0x400004,0,0);
}
void main_link_clear_native(void){
    uint8_t *g=stock_game;
    g[101]=0;g[47]=1;g[488]=0;g[444]=0;g[440]=0;g[436]=1;
    g[329]&=(uint8_t)~0x20;g[62]=0;*(uint16_t *)(g+154)=0;g[61]=0;g[340]=0;
    *(uint16_t *)(g+158)=0;*(uint32_t *)(g+500)=4;
    main_link_event_native();
}
void pairing_commit_native(void){
    uint8_t *g=stock_game;
    if(!g[324])return;
    (void)stock_config_write(126,g+1324,52);g[324]=0;
    uint8_t active[22];
    stock_memcpy(active,g+772,16);stock_memcpy(active+16,g+626,6);
    (void)stock_config_write(116,active,22);
    active[0]=83;active[1]=g[92];active[2]=g[42];active[3]=g[41];
    (void)stock_config_write(120,active,4);
    int slot=-1;
    switch(g[92]){
        case 15:slot=g[41]?3:2;break;
        case 18:slot=1;break;
        case 19:slot=0;break;
        case 20:if(!g[99])g[44]=30;break;
        default:break;
    }
    if(slot>=0){
        uint8_t *base=g+2444;
        stock_memcpy(base+22*(unsigned)slot,g+772,16);
        stock_memcpy(base+22*(unsigned)slot+16,g+626,6);
        (void)stock_config_write(119,base,88);
    }
    stock_delay(1);
}
