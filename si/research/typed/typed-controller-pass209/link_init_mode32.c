/* Diagnostic scope of initial command state machine, no transport.
 * Intent callback only records the requested descriptor and arguments.
 * Complex stages are outside this model; test driver excludes them.
 */
#include <stdint.h>
extern volatile unsigned char app_state[];
extern unsigned char descriptors[];
extern volatile unsigned char link_aux[];
extern void capture_command_intent(const void *desc,...);
extern void capture_delay_intent(unsigned ticks);
extern const unsigned char create_descriptor[];
void native_link_aux_copy(const volatile unsigned char *src){
    for(unsigned i=0;i<6;++i)link_aux[115+i]=src[i];
    for(unsigned i=0;i<6;++i)link_aux[114]+=link_aux[115+i];
}
/* Stock create adapter semantics separately proved in PASS201. Retain
 * RAM flag and explicit intent, not an actual connection. */
static void create_intent(void){
    *(volatile uint32_t*)(app_state+328)&=~(1u<<20);
    unsigned mode=app_state[92],packet=0x3306,clock=0,repetition=0;
    if(mode==15){packet=0xcc18;clock=0xe433;repetition=1;}
    else if(mode==19)packet=0x3318;
    capture_command_intent(create_descriptor,app_state+626,packet,repetition,0u,clock,1u);
}
static void finish32(volatile uint8_t *state){state[9]=36;state[8]=2;}
void native_link_initial_stage(void){
    volatile uint8_t *state=*(volatile uint8_t *volatile *)(app_state+508);
    unsigned stage=state[9];
    switch(stage){
        case 0:
            capture_command_intent(descriptors+16);
            app_state[90]=0;app_state[91]=0;app_state[460]=0;
            break;
        case 2:{
            unsigned mode=app_state[92],keyboard=app_state[41];
            app_state[647]=(mode==19?231:mode==15?(keyboard?224:230):233);
            native_link_aux_copy(app_state+644);
            capture_command_intent(descriptors+152);
            break;
        }
        case 4:capture_command_intent(descriptors+144);break;
        case 6:capture_command_intent(descriptors+136);break;
        case 8:capture_command_intent(descriptors+32);break;
        case 10:capture_command_intent(descriptors+8,UINT32_MAX,UINT32_C(1073741823));break;
        case 12:capture_command_intent(descriptors+120,1u);break;
        case 14:capture_command_intent(descriptors+168);break;
        case 16:capture_command_intent(descriptors+160,511u,0u);break;
        case 18:{
            volatile unsigned char zero_address[6];for(unsigned i=0;i<6;++i)zero_address[i]=0;
            capture_command_intent(descriptors+176,160u,160u,0u,0u,0u,zero_address,7u,0u);
            state=*(volatile uint8_t *volatile *)(app_state+508);
            state[9]=19;
            stage=20;
            /* Actual stock fallthrough emits the next descriptor. */
        }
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
        case 32:{
            if(app_state[1327]){app_state[496]=0;finish32(state);return;}
            if(app_state[101]==1){
                app_state[61]=1;
                if(app_state[92]==19){
                    capture_command_intent(descriptors+96,2u);capture_delay_intent(1);
                    capture_command_intent(descriptors,5u);
                    capture_command_intent(descriptors+48,24000u);capture_delay_intent(1);
                    capture_command_intent(descriptors+40,46400u);
                    capture_command_intent(descriptors+72,4096u,18u);
                    capture_command_intent(descriptors+88,1u);capture_delay_intent(1);
                    capture_command_intent(descriptors+64,512u,19u);
                    capture_command_intent(descriptors+104,1u);capture_delay_intent(1);
                    capture_command_intent(descriptors+128,0u);capture_delay_intent(1);
                }
                capture_command_intent(descriptors+56,3u);
                finish32(*(volatile uint8_t *volatile *)(app_state+508));
                app_state[97]=1;app_state[496]=0;
                return;
            }
            capture_command_intent(descriptors+56,0u);app_state[97]=17;
            if(!(*(volatile uint32_t*)(app_state+360)&(1u<<16))){
                *(volatile uint32_t*)(app_state+328)&=~(1u<<19);
                if(app_state[62])create_intent();
            }else{
                /* Mode18 active branch reaches hardware scheduler: excluded.
                 * Driver guarantees this branch never sees mode18. */
                if(app_state[92]==18)return;
                *(volatile uint32_t*)(app_state+360)&=~(1u<<16);
                if(app_state[62])create_intent();
                if(app_state[62]){app_state[102]=1;*(volatile uint16_t*)(app_state+218)=0;}
            }
            app_state[496]=0;finish32(*(volatile uint8_t *volatile *)(app_state+508));
            return;
        }
        default:return; /* only idle/above-range in qualified input scope */
    }
    state=*(volatile uint8_t *volatile *)(app_state+508);
    state[9]=(uint8_t)(stage+1);
}
