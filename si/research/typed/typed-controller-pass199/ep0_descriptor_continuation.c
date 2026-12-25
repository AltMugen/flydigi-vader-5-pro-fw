/* Established EP0 IRQ live-frame descriptor route only, before CSR/DMA
 * actions. Initial setup reader is actual RAM copy. Descriptor interface
 * and config callbacks are separately qualified in synthetic fixtures. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern const uint8_t stock_router_descriptors[];
extern void *stock_memcpy(void *,const void *,unsigned);
extern uint8_t *ep0_payload_copy_native(uint8_t *,unsigned);
extern uint8_t *usb_ep0_stage_native(volatile uint8_t *,unsigned,const uint8_t *,unsigned);
extern unsigned usb_config_build_native(unsigned,uint8_t *);
typedef struct Ep0 Ep0;
typedef unsigned (*SetupHook)(Ep0*,const uint8_t*);
struct Ep0 { uint8_t address,stage;uint16_t remaining;uint8_t *base,*cursor;SetupHook setup_hook;void*out_hook;uint8_t state,more,flags,reserved;uint8_t setup[8];SetupHook interfaces[5]; };
_Static_assert(offsetof(Ep0,setup)==24,"native setup ABI");
_Static_assert(offsetof(Ep0,interfaces)==32,"native interface ABI");
static void route_before_csr(void){
    Ep0 *c=(Ep0 *)(*(uint8_t **)(stock_game+412)+512);
    ep0_payload_copy_native(c->setup,8);c->stage=3;
    unsigned recipient=c->setup[0]&31;
    if(c->setup_hook&&c->setup_hook(c,c->setup))return;
    if(recipient==1){unsigned idx=c->setup[4];if(idx<=4&&c->interfaces[idx])c->interfaces[idx](c,c->setup);return;}
    if(recipient!=0||c->setup[1]!=6)return;
    unsigned type=c->setup[3],index=c->setup[2],want=c->setup[6]|((unsigned)c->setup[7]<<8),n=0;
    unsigned mode=stock_game[92];const uint8_t *src=0;
    /* Original constants relative to the stock descriptor table +47. */
    const uint8_t *d=stock_router_descriptors+47;
    if(type==1){src=d+(mode==10?1447:1465);n=18;}
    else if(type==2){n=usb_config_build_native(0,c->base);}
    else if(type==3){
        if(index==0){src=d;n=4;}
        else if(index==1){src=d+3052;n=38;}
        else if(index==2){src=d+(mode==10?3170:2512);n=mode==10?42:30;}
        else if(index==3){src=d+2354;n=26;}
        else if(index==0xee){src=d+3090;n=40;}
        else c->base[0]=0;
    }
    if(src){stock_memcpy(c->base,src,n);n=c->base[0];}
    if(n)usb_ep0_stage_native((volatile uint8_t*)c,want,c->base,n);
}

/* Synthetic diagnostic continuation: physical CSR/endpoint output is an
 * explicit external boundary in the test. Stage4 is out of this scope. */
extern void stock_ep0_csr_write(unsigned);
extern void usb_ep0_tx_native(void *);
void ep0_descriptor_route_native(void){
    route_before_csr();
    Ep0*c=(Ep0 *)(*(uint8_t **)(stock_game+412)+512);
    if(c->stage==0)stock_ep0_csr_write(72);
    else if(c->stage==1||c->stage==2)stock_ep0_csr_write(64);
    else if(c->stage==3){c->stage=0;stock_ep0_csr_write(96);}
    else return;
    if(c->stage==1)usb_ep0_tx_native(c);
}
