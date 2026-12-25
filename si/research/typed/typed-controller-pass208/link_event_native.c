/* Diagnostic software event sequencer; records command intents instead of
 * executing any command. Input event buffer is bounded and initialized. */
#include <stdint.h>
extern volatile unsigned char app_state[];
extern volatile unsigned char secondary_state[];
extern unsigned char descriptors[];
extern void capture_command_intent(const void *desc,...);
void native_link_event(const unsigned char *event){
    if((app_state[101]==1||secondary_state[92]==3)&&event[5]==8)app_state[496]=0;
    unsigned handle=(unsigned)event[3]|((unsigned)event[4]<<8);
    if(handle!=(unsigned)*(volatile uint16_t*)(app_state+194))return;
    app_state[496]=0;
    while(app_state[87]<=4){
        switch(app_state[87]){
        case 0:{
            volatile unsigned char zero_address[6];for(unsigned i=0;i<6;++i)zero_address[i]=0;
            capture_command_intent(descriptors+176,160u,160u,0u,0u,0u,zero_address,7u,0u);break;
        }
        case 1:capture_command_intent(descriptors+184,22u,22u,descriptors+1695);break;
        case 2:{
            unsigned len=app_state[64];
            if(!len){len=13;app_state[64]=13;for(unsigned i=0;i<13;++i)app_state[1376+i]=descriptors[625+i];}
            capture_command_intent(descriptors+192,len,len,app_state+1376);break;
        }
        case 3:capture_command_intent(descriptors+200,1u);app_state[436]=0;break;
        case 4:break;
        }
        ++app_state[87];
    }
}
