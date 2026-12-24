/* Natural GRB waveform encoder and submission boundary. Tests replace
 * every hardware/RTOS call with a synthetic observer; no actual DMA. */
#include <stdint.h>
extern uint8_t stock_game[],stock_led_dma[],stock_led_semaphore[];
extern int stock_led_wait(void*,unsigned);
extern void stock_spi_enable(unsigned,unsigned),stock_spi_baud(unsigned,unsigned),stock_spi_send(unsigned,const void*,unsigned,unsigned);
extern void *stock_memcpy(void*,const void*,unsigned);
uint8_t led_clamp_native(int32_t value){
    if(value<0)return 0;
    return value>255?255:(uint8_t)value;
}
void led_submit_native(void){
    uint8_t waveform[240];
    const uint8_t *grb=stock_game+1928;
    for(unsigned i=0;i<30;i++){
        uint8_t v=grb[i];
        for(unsigned j=0;j<8;j++)waveform[8*i+j]=(v&(128u>>j))?252:192;
    }
    (void)stock_led_wait(stock_led_semaphore,0);
    stock_spi_enable(2,1);
    stock_memcpy(stock_led_dma,waveform,240);
    stock_led_dma[240]=0;
    stock_spi_baud(2,8000000);
    stock_spi_send(2,stock_led_dma,241,0);
}
