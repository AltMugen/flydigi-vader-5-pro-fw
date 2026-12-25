/* Scoped stock software version response for A5/01.
 * No update operation, writes, or transport is executed. */
#include <stdint.h>
extern void capture_config_reply(const uint8_t *,unsigned);
void native_version_read_reply(void){
    uint8_t response[20];
    for(unsigned i=0;i<20;++i)response[i]=0;
    response[0]=165;response[1]=1;response[6]=54;response[7]=5;
    for(unsigned i=0;i<19;++i)response[19]=(uint8_t)(response[19]+response[i]);
    capture_config_reply(response,20);
}
