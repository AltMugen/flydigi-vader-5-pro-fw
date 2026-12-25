/* Standard/class USB software control requests. Only RAM staging.
 * Class request 254 invokes original hardware endpoint setup and is outside
 * the qualification domain. No actual endpoint or storage operation. */
#include <stdint.h>
extern uint8_t *usb_ep0_stage_native(volatile uint8_t*,unsigned,const uint8_t*,unsigned);
int native_usb_class_control(volatile uint8_t *context,const uint8_t *setup){
    unsigned group=setup[0]&0x60u,code=setup[1];
    if(group==0){
        if(code==0||code==11)context[1]=0;
        else if(code==10){
            uint8_t zero=0;
            (void)usb_ep0_stage_native(context,setup[6]|((unsigned)setup[7]<<8),&zero,1);
        }
    }else if(group==32&&code==255)context[1]=0;
    return 0;
}
