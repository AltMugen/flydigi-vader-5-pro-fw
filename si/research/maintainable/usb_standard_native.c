/* Standard request hook on the board-specific USB state machine.
 * Diagnostic only. Hardware, reset and endpoint configuration are explicit
 * external boundaries; SIE register is synthetic in the interpreter. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern volatile uint32_t stock_sie_control;
extern const uint8_t stock_wireless_name[];
extern uint8_t *usb_ep0_stage_native(volatile uint8_t*,unsigned,const uint8_t*,unsigned);
extern unsigned stock_usb_power_read(void);
extern void stock_usb_power_write(unsigned);
extern void stock_usb_endpoint_config(unsigned,unsigned,unsigned,unsigned);
extern void stock_disconnect(void),stock_delay(unsigned),stock_reset(void);
typedef struct {
    uint8_t field0,stage;
    uint16_t remaining;
    uint8_t *buffer,*cursor;
    uint32_t field12,callback;
    uint8_t state,more;
} UsbControl;
_Static_assert(offsetof(UsbControl,buffer)==4&&offsetof(UsbControl,state)==20,"USB context ABI");
static inline unsigned le16(const uint8_t*p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static void restart(void){
    if(stock_game[440])stock_disconnect();
    stock_delay(1);stock_reset();
}
static void configure(void){
    uint8_t*g=stock_game;
    stock_usb_power_write(stock_usb_power_read()|1u);
    g[224]=1;*(uint32_t *)(g+328)|=0x200181u;g[120]=0;
    stock_usb_endpoint_config(129,3,0,0x119f8);
    if(g[92]==12)stock_usb_endpoint_config(130,3,0,0x11b4c);
    *(uint32_t *)(g+868)=0x1e0033e;
    stock_usb_endpoint_config(2,3,1,0x11b08);
    stock_sie_control&=~(1u<<21);stock_sie_control&=~(1u<<20);
    if(g[92]==10)*(uint32_t *)(g+328)|=1u<<13;
}
unsigned usb_standard_native(UsbControl*c,const uint8_t*p){
    uint8_t*g=stock_game;unsigned recipient=p[0]&31u,req=p[1],requested=le16(p+6);
    if(recipient==2){
        unsigned index=le16(p+4),ep=index&15;
        if(!ep)return 0;
        if(req==0){
            if(c->state!=4){if(c->state==2||c->state==3)c->stage=3;return 1;}
            if((ep==1&&(index&128))||ep==2){
                c->buffer[0]=c->buffer[1]=0;
                (void)usb_ep0_stage_native((volatile uint8_t*)c,requested,c->buffer,2);
            }else c->stage=3;
        }else if(req==1||req==3){
            if(c->state>=2&&c->state<=4)c->stage=3;
        }
        return 1;
    }
    if(recipient)return 0;
    if(req==0){
        uint16_t zero=0;
        (void)usb_ep0_stage_native((volatile uint8_t*)c,requested,(const uint8_t*)&zero,2);
        return 1;
    }
    if(req==9){configure();return 0;}
    if(req!=6)return 0;
    unsigned value=le16(p+2);
    if(value==256){
        if(requested==8){g[48]=1;if(g[92]!=18)restart();}
        else if(requested==64){if(g[340])restart();g[48]=0;g[92]=18;}
        return 0;
    }
    if(value==772)*(uint32_t *)(g+332)|=1u<<14;
    if((value&65534u)==776&&c->state!=2){
        (void)usb_ep0_stage_native((volatile uint8_t*)c,requested,stock_wireless_name,40);return 1;
    }
    return 0;
}
