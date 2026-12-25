/* Diagnostic volatile-RAM packet builders. Allocation/free/packet intent
 * callbacks are explicit fixture boundaries; no actual transmit hook. */
#include <stdint.h>
extern volatile unsigned char app_state[];
extern unsigned char *fixture_alloc(unsigned length);
extern void fixture_free(unsigned char *p);
extern void capture_packet_intent(const unsigned char *p,unsigned length);
static void build(unsigned char *packet,const unsigned char *payload,unsigned len,uint8_t code){
    packet[0]=2;packet[1]=app_state[194];packet[2]=app_state[195]|32;
    packet[3]=(uint8_t)(len+7);packet[4]=0;packet[5]=(uint8_t)(len+3);packet[6]=0;
    packet[7]=app_state[204];packet[8]=app_state[205];packet[9]=27;packet[10]=code;packet[11]=0;
    for(unsigned i=0;i<len;++i)packet[12+i]=payload[i];
    capture_packet_intent(packet+1,(unsigned)packet[3]+3);
}
int native_packet39(const unsigned char *payload,unsigned len){
    unsigned char *copy=fixture_alloc(512);
    for(unsigned i=0;i<len;++i)copy[i]=payload[i];
    unsigned char *packet=fixture_alloc(512);
    /* Original branch skips freeing the second allocation when disabled.
     * Preserve observed intent here; do not use this as production code. */
    if(app_state[468]){build(packet,copy,len,39);fixture_free(packet);}
    fixture_free(copy);return 0;
}
int native_packet23(const unsigned char *payload,unsigned len){
    unsigned char *copy=fixture_alloc(512);
    for(unsigned i=0;i<len;++i)copy[i]=payload[i];
    unsigned char *packet=fixture_alloc(512);
    build(packet,copy,len,23);
    fixture_free(packet);fixture_free(copy);return 0;
}
