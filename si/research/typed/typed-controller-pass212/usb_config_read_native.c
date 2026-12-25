/* Scoped USB read response using the existing software config record.
 * The original pre-response hardware call is outside the model.
 * Explicit submission intent only; no USB or persistent operation. */
#include <stdint.h>
extern volatile unsigned char game[];
extern void capture_usb_submit(const volatile uint8_t*,unsigned);
void native_usb_config_read(void){
    volatile uint8_t *reply=game+1692;
    reply[0]=85;reply[1]=170;reply[2]=160;reply[3]=96;reply[4]=80;
    for(unsigned i=0;i<13;++i)reply[5+i]=game[695+i];
    capture_usb_submit(reply,64);
}
