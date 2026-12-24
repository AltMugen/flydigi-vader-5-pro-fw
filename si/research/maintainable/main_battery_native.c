/* Battery math and one bounded user_main queue event. All hardware and
 * actual report/LED service remain outside this offline test boundary.
 * Reference must be nonzero, as in the original valid ADC-table domain. */
#include <stdint.h>
extern uint8_t stock_game[];
extern const uint16_t stock_battery_trim;
extern const uint8_t stock_user_task_channel[];
extern void stock_delay(unsigned),stock_event_post(const void*,unsigned,unsigned,unsigned);
extern void main_periodic_tail_native(void);
extern int32_t companion_imu_push(void);
extern void stock_gamepad_service(void),stock_animation_render(void);
typedef struct {uint32_t channel;uint16_t value;uint16_t reserved;} AdcEntry;
_Static_assert(sizeof(AdcEntry)==8,"ADC table ABI");
uint16_t __attribute__((noinline)) adc_lookup_native(uint32_t channel){
    const AdcEntry *table=(const AdcEntry *)(stock_game+1820);
    for(unsigned i=0;i<8;i++)if(table[i].channel==channel)return table[i].value;
    return 0;
}
static void battery_level(uint16_t mv){
    uint8_t *g=stock_game;
    switch(g[22]){
    case 0:
        if(mv<=3449){g[22]=0;++g[23];}
        else{g[22]=mv>3600;g[23]=0;}break;
    case 1:g[22]=mv<3500?0:mv>3700?2:1;break;
    case 2:g[22]=mv<3600?1:mv>3900?3:2;g[23]=0;break;
    case 3:g[22]=mv<3800?2:mv>4100?4:3;g[23]=0;break;
    case 4:g[22]=(mv&0xffe0u)>=4000?4:3;g[23]=0;break;
    default:g[22]=4;break;
    }
}
void __attribute__((noinline)) main_battery_tick_native(void){
    uint8_t *g=stock_game;g[124]+=2;
    uint16_t ref=adc_lookup_native(15),bat=adc_lookup_native(0x50000f);
    unsigned trim=(stock_battery_trim>>4)&31u;
    /* Truncate the original positive double 1168 +/- trim*3.2 before
     * the integer ratio. All 64 trim/sign values checked separately. */
    unsigned vref=(stock_battery_trim&512u)?1168u-(trim*16u+4u)/5u:1168u+trim*16u/5u;
    uint32_t *sum=(uint32_t *)(g+292);
    if(ref){
        *sum+=((vref*bat/ref)<<2);
        if(++g[21]>63){battery_level((uint16_t)(*sum>>6));*sum=0;g[21]=0;}
    }
    g[125]=(uint8_t)((g[22]>4?4:g[22])<<5);
}
static void post_tick(unsigned event){stock_event_post(stock_user_task_channel,event,0,0);}
void main_event_native(unsigned result,uint32_t event){
    uint8_t *g=stock_game;
    if(result!=13)return;
    if(event==0x400001){g[352]=0;stock_delay(1);}
    else if(event==0x400003){
        stock_delay(1);
        if(g[352]){post_tick(0x400007);return;}
        if(g[96]){
            stock_delay(2);uint32_t *n=(uint32_t *)(g+356);
            if(++*n>=101){*n=0;g[96]=0;}
        }else{
            main_battery_tick_native();(void)companion_imu_push();main_periodic_tail_native();
            stock_gamepad_service();stock_animation_render();
        }
    }else return;
    post_tick(0x400003);
}
