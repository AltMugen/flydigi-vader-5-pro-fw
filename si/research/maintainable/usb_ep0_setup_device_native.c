/* Scoped EP0 setup packet device/endpoint dispatch after CSR setup-ready.
 * Descriptor and registered interface/setup hook paths are not admitted. */
#include <stdint.h>
extern uint8_t stock_game[];
extern volatile uint32_t stock_sie[],stock_usb_port[];
extern void stock_setup_read(uint8_t*,unsigned),stock_ep0_csr_write(unsigned),stock_usb_address_write(unsigned);
extern void stock_ep_rx_csr(unsigned,unsigned),stock_ep_tx_csr(unsigned,unsigned);
extern unsigned stock_ep0_csr_read(void);
extern void usb_ep0_tx_native(void*);
extern uint8_t *usb_ep0_stage_native(volatile uint8_t*,unsigned,const uint8_t*,unsigned);
extern _Noreturn void scope_unqualified(void);
typedef struct {
    uint8_t address,stage;
    uint16_t remaining;
    uint8_t *base,*cursor;
    void *setup_hook,*out_hook;
    uint8_t state,more,flags,reserved;
    uint8_t setup[8];
    void *interfaces[5];
} Ep0;
static inline __attribute__((always_inline)) unsigned le16(const uint8_t*p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static inline __attribute__((always_inline)) void reply(Ep0*c,unsigned count) {
    (void)usb_ep0_stage_native((volatile uint8_t*)c,le16(c->setup+6),c->base,count);
}
static inline __attribute__((always_inline)) void status(Ep0*c){c->base[0]=c->base[1]=0;reply(c,2);}
void usb_ep0_setup_device_native(void) {
    uint8_t *allocation=*(uint8_t **)(stock_game+412);
    Ep0*c=(Ep0*)(allocation+512);
    stock_setup_read(c->setup,8);
    c->stage=3;
    if(c->setup_hook)scope_unqualified();
    const uint8_t*p=c->setup;
    unsigned recipient=p[0]&31u;
    if(recipient==0){
        switch(p[1]){
        case 0:if(c->state!=2)status(c);break;
        case 1:
            if(p[2]==2)break;
            /* fall through */
        case 3:
            if(p[2]==1&&(c->state==3||c->state==4)){c->stage=0;}
            break;
        case 5:
            if(c->state==4||p[2]==128)break;
            c->address=p[2];
            if(le16(p+4)||le16(p+6))c->stage=4;
            else{c->flags|=2;c->stage=0;}
            break;
        case 6:scope_unqualified();
        case 8:if(c->state!=2){c->base[0]=c->state==4;reply(c,1);}break;
        case 9:
            if(le16(p+4)||le16(p+6)||c->state==2)break;
            if(p[2]==1){c->stage=0;c->state=4;}
            else if(p[2]==0){c->stage=0;c->state=3;stock_sie[0]|=0x100000;stock_sie[0]|=0x200000;stock_sie[0]|=0x400000;stock_sie[0]|=0x800000;}
            break;
        default:break;
        }
    }else if(recipient==2){
        unsigned index=le16(p+4),ep=index&15;
        if(p[1]==0){if(c->state!=2&&(c->state!=3||!ep))status(c);}
        else if(p[1]==1){
            if(c->state==4){
                if(!p[2]){if(index&128)stock_ep_tx_csr(ep,64);else stock_ep_rx_csr(ep,128);c->stage=0;}
            }else if(c->state==3&&!ep)c->stage=0;
        }else if(p[1]==3){
            if(c->state==4||(c->state==3&&!ep))c->stage=0;
        }
    }else if(recipient==1){
        unsigned ifc=p[4];
        if(ifc<=4&&c->interfaces[ifc])scope_unqualified();
    }
    switch(c->stage){
    case 0:stock_ep0_csr_write(72);break;
    case 1:case 2:stock_ep0_csr_write(64);break;
    case 3:c->stage=0;stock_ep0_csr_write(96);break;
    case 4:{
        unsigned addr=c->address;stock_ep0_csr_write(96);
        while(!(stock_ep0_csr_read()&4)){}
        while(stock_sie[0]&0x30000u){}
        stock_usb_port[0]|=0x90c;stock_usb_address_write(addr);c->address=0;break;
    }default:return;
    }
    if(c->stage==1)usb_ep0_tx_native(c);
}
