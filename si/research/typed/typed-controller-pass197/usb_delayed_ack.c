/* Source-only software paths: USB handshake, bounded read-only virtual-SPI
 * replies and validated pure RAM rumble closure. The existing stock motor
 * sink is a genuine RTS; no physical rumble effect is represented.
 * Scope: USB-only, no delayed ACK, no serial config or SPI writes, no actual
 * transport. Caller must enforce scoped commands; unsupported branches are
 * not reconstructed here. Transport helper is separately verified in tests
 * under stock inhibit/link gates. */
#include <stdint.h>
extern uint8_t stock_game[];
extern void rumble_apply_native(void);
extern void stock_delay_ticks(unsigned ticks);
extern const uint8_t stock_reply_mcu[];
extern const uint8_t stock_reply_base[],stock_reply_info[];
extern const uint8_t stock_status81[];
extern void *stock_memcpy(void *,const void *,unsigned);
extern unsigned xinput_submit_native(const uint8_t *,unsigned);
static inline unsigned word(unsigned n){return *(uint32_t *)(stock_game+n);}
static inline void setword(unsigned n,unsigned v){*(uint32_t *)(stock_game+n)=v;}
static void reply_status(uint8_t *p){
    p[1]=stock_game[124];p[2]=stock_game[125];
    for(unsigned i=0;i<9;++i)p[3+i]=stock_game[789+i];
    if(stock_game[516]){p[4]|=128;if(word(336)!=4)p[2]|=16;}
}
void rumble_extract_native(const uint8_t *request){
    const uint8_t *p=request+(stock_game[520]?0:9);
    for(unsigned i=0;i<10;++i)stock_game[804+i]=p[i];
    rumble_apply_native();
}
void switch_read_only_reply_native(const uint8_t *request){
    unsigned cmd=stock_game[123];
    if(cmd==0x43)return;
    uint8_t *p=stock_game+1692;
    stock_game[122]=49;
    for(unsigned i=0;i<49;++i)p[i]=(cmd==2?stock_reply_info:stock_reply_base)[i];
    if(cmd==0x10){
        unsigned addr=request[11]|((unsigned)request[12]<<8),len=request[15];
        *(uint16_t *)(stock_game+220)=addr;stock_game[126]=len;
        unsigned off=(uint16_t)(addr-0x6000),base=3444;
        if((addr&0x8000)&&(addr>>6)<=512){off=addr&255;base=1756;}
        if((base==1756&&off<64)||(base==3444&&off<=168)){
            /* Original valid-input domain only; virtual SPI RAM reads. */
            p[13]=0x90;p[15]=request[11];p[16]=request[12];p[19]=len;
            for(unsigned i=0;i<len;++i)p[20+i]=stock_game[base+off+i];
        }else p[15]=3;
    }else if(cmd==3){if(request[11]==0x30||request[11]==0x31)stock_game[121]=request[11];}
    else if(cmd==0x21){for(unsigned i=0;i<49;++i)p[i]=stock_reply_mcu[i];}
    else if(cmd==0x22||cmd==0x48||cmd==6){}
    else if(cmd==2){for(unsigned i=0;i<6;++i)p[19+i]=stock_game[649-i];}
    else if(cmd==4)p[13]=0x83;
    else if(cmd!=8&&cmd!=0x38)p[15]=3;
    p[14]=cmd;reply_status(p);stock_game[524]=1;
    if(cmd==6&&request[11]==0)stock_game[528]=1;
    if(cmd==0x10||cmd==3||cmd==0x21||cmd==0x22||cmd==0x48)rumble_extract_native(request);
}
void usb_status81_native(void){
    uint8_t *p=stock_game+1692;
    stock_game[58]=stock_game[59]=0;stock_game[120]=2;
    for(unsigned i=0;i<64;++i)p[i]=stock_status81[i];
    for(unsigned i=0;i<6;++i)p[4+i]=stock_game[644+i];
    stock_game[121]=0x30;(void)xinput_submit_native(p,64);
}
static void handshake_reply(unsigned id){
    uint8_t *p=stock_game+1692;
    for(unsigned i=0;i<64;++i)p[i]=0;
    p[0]=0x81;p[1]=id;(void)xinput_submit_native(p,64);
}
static void delayed_ack(void){
    if(!stock_game[528])return;
    stock_delay_ticks(1);stock_game[528]=0;handshake_reply(3);
    setword(328,word(328)|(1u<<27));setword(332,word(332)|(1u<<19));
}
void usb_handshake_native(void){
    unsigned ready=stock_game[0];if(!ready)return;
    uint8_t *p=stock_game+1436;
    if(ready&1){stock_memcpy(p,stock_game+2732,64);ready=stock_game[0]&~1u;}
    else if(ready&2){stock_memcpy(p,stock_game+2796,64);ready=stock_game[0]&~2u;}
    else ready=0;
    stock_game[0]=ready;
    /* Valid serial read/write commands excluded from this source scope. */
    if((word(328)&0x8000)&&p[0]==0x55&&p[1]==0xaa){
        /* Only malformed serial request scope; actual config operations excluded. */
        if((p[2]!=0xa0&&p[2]!=0xa1)||p[3]!=0x60||p[4]!=0x50)delayed_ack();
        return;
    }
    if(p[0]==1){
        stock_game[520]=1;stock_game[340]=0;setword(328,word(328)&~(1u<<27));stock_game[123]=p[10];switch_read_only_reply_native(p);
        if(stock_game[524]){stock_game[524]=0;(void)xinput_submit_native(stock_game+1692,64);}
    }else if(p[0]==0x10){
        for(unsigned i=0;i<10;++i)stock_game[804+i]=p[i];
        rumble_apply_native();return;
    }else if(p[0]==0x80){
        setword(328,word(328)&~(1u<<27));
        if(p[1]==1)usb_status81_native();
        else if(p[1]==2){stock_game[120]=3;stock_game[520]=1;handshake_reply(2);}
        else if(p[1]==3){handshake_reply(3);setword(328,word(328)|(1u<<27));if(word(332)&(1u<<17))setword(332,(word(332)&~(1u<<17))|(1u<<18));}
        else if(p[1]==5)setword(332,word(332)|(1u<<17));
    }
    delayed_ack();
}
