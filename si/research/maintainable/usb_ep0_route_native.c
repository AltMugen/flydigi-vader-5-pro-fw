/* EP0 control-routing software core. IRQ architectural entry/exit and
 * interrupt-status read/endpoint dispatch are separate from this scope.
 * Only isolated finite synthetic bus operations are tested. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern volatile uint32_t stock_sie[],stock_usb_port[];
extern const uint8_t stock_device_x360[],stock_device_switch[],stock_lang[],stock_string1[],stock_string2_x360[],stock_string2_switch[],stock_string3[],stock_string_ee[];
extern void stock_usb_address_write(unsigned),stock_ep0_csr_write(unsigned),stock_setup_read(uint8_t*,unsigned),stock_ep_rx_csr(unsigned,unsigned),stock_ep_tx_csr(unsigned,unsigned);
extern unsigned stock_ep0_csr_read(void),stock_root_config(unsigned,uint8_t*);
extern void *stock_memcpy(void*,const void*,unsigned);
extern uint8_t *usb_ep0_stage_native(volatile uint8_t*,unsigned,const uint8_t*,unsigned);
typedef struct Ep0 Ep0;
typedef unsigned (*SetupHook)(Ep0*,const uint8_t*);
typedef void (*InterfaceHook)(Ep0*,const uint8_t*);
struct Ep0 {
    uint8_t address,stage;
    uint16_t remaining;
    uint8_t *base,*cursor;
    SetupHook setup_hook,out_hook;
    uint8_t state,more,flags,reserved;
    uint8_t setup[8];
    InterfaceHook interfaces[5];
};
_Static_assert(offsetof(Ep0,setup)==24&&offsetof(Ep0,interfaces)==32,"EP0 context ABI");
extern void usb_ep0_tx_native(Ep0*);
static inline unsigned le16(const uint8_t*p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static void reply(Ep0*c,unsigned count){(void)usb_ep0_stage_native((volatile uint8_t*)c,le16(c->setup+6),c->base,count);}
static void status(Ep0*c){c->base[0]=c->base[1]=0;reply(c,2);}
static void stage4_receive(Ep0*c){c->stage=0;stock_usb_address_write(0);stock_usb_port[0]&=~0x900u;}
static void endpoint_setup(Ep0*c){
    const uint8_t*p=c->setup;unsigned ep=p[4]&15,index=le16(p+4);
    switch(p[1]){
    case 0:
        if(c->state==2||(c->state==3&&ep))return;
        status(c);return;
    case 1:
        if(c->state==4){
            if(p[2])return;
            if(index&128)stock_ep_tx_csr(ep,64);else stock_ep_rx_csr(ep,128);
            c->stage=0;
        }else if(c->state==3&&!ep)c->stage=0;
        return;
    case 3:if(c->state==4||(c->state==3&&!ep))c->stage=0;return;
    default:return;
    }
}
static void descriptor(Ep0*c){
    unsigned value=le16(c->setup+2),kind=value>>8,index=value&255,n=0;
    const uint8_t *src=0;
    if(kind==1){src=stock_game[92]==10?stock_device_x360:stock_device_switch;n=18;}
    else if(kind==2){n=stock_root_config(0,c->base);}
    else if(kind==3){
        switch(index){
        case 0:src=stock_lang;n=4;break;
        case 1:src=stock_string1;n=38;break;
        case 2:if(stock_game[92]==10){src=stock_string2_x360;n=42;}else{src=stock_string2_switch;n=30;}break;
        case 3:src=stock_string3;n=26;break;
        case 238:src=stock_string_ee;n=40;break;
        default:break;
        }
    }
    if(src&&n){stock_memcpy(c->base,src,n);n=c->base[0];}
    if(n)reply(c,n);
}
static void device_setup(Ep0*c){
    const uint8_t*p=c->setup;
    switch(p[1]){
    case 0:if(c->state!=2)status(c);return;
    case 1:case 3:if(p[2]==1&&(c->state==3||c->state==4))c->stage=0;return;
    case 5:
        if(c->state==4||p[2]==128)return;
        c->address=p[2];
        if(le16(p+4)||le16(p+6))c->stage=4;
        else{c->flags|=2;c->stage=0;}
        return;
    case 6:descriptor(c);return;
    case 8:if(c->state!=2){c->base[0]=c->state==4;reply(c,1);}return;
    case 9:
        if(le16(p+4)||le16(p+6)||c->state==2)return;
        if(p[2]==1){c->stage=0;c->state=4;}
        else if(p[2]==0){c->stage=0;c->state=3;stock_sie[0]|=0x100000;stock_sie[0]|=0x200000;stock_sie[0]|=0x400000;stock_sie[0]|=0x800000;}
        return;
    default:return;
    }
}
static void finalize(Ep0*c){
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
void usb_ep0_route_native(void){
    uint8_t *allocation=*(uint8_t **)(stock_game+412);
    if(!allocation)return;
    Ep0*c=(Ep0*)(allocation+512);
    if(c->flags&2){c->state=3;stock_usb_address_write(c->address);c->flags&=(uint8_t)~2u;}
    unsigned csr=stock_ep0_csr_read();
    if(csr&4){stock_ep0_csr_write(0);if(c->stage!=4)c->stage=0;return;}
    if(csr&16){
        stock_ep0_csr_write(128);
        if(c->stage==4){if(csr&1)stage4_receive(c);return;}
        c->stage=0;
    }
    switch(c->stage){
    case 0:
        if(!(csr&1))return;
        stock_setup_read(c->setup,8);c->stage=3;
        if(!c->setup_hook||!c->setup_hook(c,c->setup)){
            unsigned recipient=c->setup[0]&31u;
            if(recipient==0)device_setup(c);
            else if(recipient==1){unsigned ifc=c->setup[4];if(ifc<=4&&c->interfaces[ifc])c->interfaces[ifc](c,c->setup);}
            else if(recipient==2)endpoint_setup(c);
        }
        finalize(c);return;
    case 1:usb_ep0_tx_native(c);return;
    case 2:
        if(!(csr&1))return;
        if(c->out_hook){c->stage=(uint8_t)c->out_hook(c,c->setup);if(c->stage!=2)c->out_hook=0;}
        else c->stage=0;
        stock_ep0_csr_write(c->stage?64:72);return;
    case 4:if(csr&1)stage4_receive(c);return;
    default:return;
    }
}
