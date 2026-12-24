/* Diagnostic EP0 bus reset/resume/suspend transitions. Context required.
 * Only synthetic register words and known callback entries in tests. */
#include <stdint.h>
extern uint8_t stock_game[];
extern volatile uint32_t stock_sie[],stock_usb_port[];
extern void stock_usb_address_write(unsigned);
extern unsigned stock_usb_register_read(unsigned);
typedef void (*Reset)(unsigned,int);
static inline uint8_t *context(void){return *(uint8_t **)(stock_game+412);}
void usb_bus_reset_native(unsigned controller){
    context()[532]=2;stock_usb_address_write(0);
    stock_sie[0]|=0x100000;stock_sie[0]|=0x200000;stock_sie[0]|=0x400000;stock_sie[0]|=0x800000;
    if(!context())return;
    for(unsigned i=0;i<5;i++){
        Reset reset=((Reset *)(context()+564))[i];if(reset)reset(controller,-1);
    }
}
void usb_bus_resume_native(void){
    stock_sie[0]|=1;stock_usb_port[0]&=~0x900u;
    stock_usb_address_write(context()[512]);context()[532]=3;
}
unsigned usb_bus_suspend_native(void){
    stock_usb_port[0]|=0x40;stock_usb_port[0]&=~0x10u;stock_usb_port[0]|=0x900;
    stock_sie[0]&=~1u;stock_usb_port[0]|=4;stock_usb_port[0]|=0x900;stock_sie[0]&=~1u;
    return stock_usb_register_read(6);
}
