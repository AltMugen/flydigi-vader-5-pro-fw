/* Diagnostic scope of initial command state machine, no transport.
 * Intent callback only records the requested descriptor and arguments.
 * Complex stages are outside this model; test driver excludes them.
 */
#include <stdint.h>
extern volatile unsigned char app_state[];
extern unsigned char descriptors[];
extern void capture_command_intent(const void *desc,...);
void native_link_initial_stage(void){
    volatile uint8_t *state=*(volatile uint8_t *volatile *)(app_state+508);
    unsigned stage=state[9];
    switch(stage){
        case 0:
            capture_command_intent(descriptors+16);
            app_state[90]=0;app_state[91]=0;app_state[460]=0;
            break;
        case 4:capture_command_intent(descriptors+144);break;
        case 6:capture_command_intent(descriptors+136);break;
        case 8:capture_command_intent(descriptors+32);break;
        case 10:capture_command_intent(descriptors+8,UINT32_MAX,UINT32_C(1073741823));break;
        case 12:capture_command_intent(descriptors+120,1u);break;
        case 14:capture_command_intent(descriptors+168);break;
        case 16:capture_command_intent(descriptors+160,511u,0u);break;
        case 20:capture_command_intent(descriptors+184,22u,22u,descriptors+1695);break;
        case 22:{
            unsigned len=app_state[64];
            if(!len){len=13;app_state[64]=13;for(unsigned i=0;i<13;++i)app_state[1376+i]=descriptors[625+i];}
            capture_command_intent(descriptors+192,len,len,app_state+1376);
            break;
        }
        case 24:
            capture_command_intent(descriptors+200,app_state[436]!=0);
            app_state[436]=0;break;
        case 26:{
            unsigned mode=app_state[92],keyboard=app_state[41];
            unsigned offset=mode==19?1858:mode==15?(keyboard?216:224):736;
            capture_command_intent(descriptors+24,descriptors+offset);break;
        }
        case 28:{
            unsigned mode=app_state[92];
            capture_command_intent(descriptors+80,mode==15?9476u:mode==19?1288u:9480u);break;
        }
        case 30:{
            unsigned mode=app_state[92],keyboard=app_state[41];
            unsigned offset=mode==19?4481:mode==15?(keyboard?4737:4993):5249;
            capture_command_intent(descriptors+112,1u,descriptors+offset);break;
        }
        default:return; /* only idle/above-range in qualified input scope */
    }
    state=*(volatile uint8_t *volatile *)(app_state+508);
    state[9]=(uint8_t)(stage+1);
}
