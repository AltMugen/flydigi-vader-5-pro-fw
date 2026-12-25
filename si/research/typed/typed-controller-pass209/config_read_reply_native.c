/* Read-only bank/lane config response body. The caller has already
 * validated the incoming packet and checksum; no configuration write.
 * Output is an explicit software packet intent, not a transmission. */
#include <stdint.h>
extern void capture_config_reply(const uint8_t *packet,unsigned len);
void native_config_read_reply(const uint8_t *config,uint8_t bank,uint8_t lane){
    if((bank|lane)>7)return;
    uint8_t response[20];
    response[0]=187;
    response[1]=(uint8_t)(bank+48);
    response[2]=lane;
    const uint8_t *record=config+213+128u*bank+16u*lane;
    for(unsigned i=0;i<16;++i)response[3+i]=record[i];
    unsigned sum=0;
    for(unsigned i=0;i<19;++i)sum+=response[i];
    response[19]=(uint8_t)sum;
    capture_config_reply(response,20);
}
