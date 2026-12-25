/* Source-only software paths: USB handshake and read-only Switch replies.
 * Scope: USB-only, no delayed ACK, no serial config or SPI writes, no actual
 * transport. Caller must enforce scoped commands; unsupported branches are
 * not reconstructed here. Transport helper is separately verified in tests
 * under stock inhibit/link gates. */
#include <stdint.h>
extern uint8_t stock_game[];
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
void switch_read_only_reply_native(const uint8_t *request){
    (void)request;
    unsigned cmd=stock_game[123];
    if(cmd==0x43)return;
    uint8_t *p=stock_game+1692;
    stock_game[122]=49;
    for(unsigned i=0;i<49;++i)p[i]=(cmd==2?stock_reply_info:stock_reply_base)[i];
    if(cmd==2){for(unsigned i=0;i<6;++i)p[19+i]=stock_game[649-i];}
    else if(cmd==4)p[13]=0x83;
    else if(cmd!=8&&cmd!=0x38)p[15]=3;
    p[14]=cmd;reply_status(p);stock_game[524]=1;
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
void usb_handshake_native(void){
    unsigned ready=stock_game[0];if(!ready)return;
    uint8_t *p=stock_game+1436;
    if(ready&1){stock_memcpy(p,stock_game+2732,64);ready=stock_game[0]&~1u;}
    else if(ready&2){stock_memcpy(p,stock_game+2796,64);ready=stock_game[0]&~2u;}
    else ready=0;
    stock_game[0]=ready;
    /* Valid serial read/write commands excluded from this source scope. */
    if((word(328)&0x8000)&&p[0]==0x55&&p[1]==0xaa)return;
    if(p[0]==1){
        stock_game[520]=1;stock_game[340]=0;setword(328,word(328)&~(1u<<27));stock_game[123]=p[10];switch_read_only_reply_native(p);
        if(stock_game[524]){stock_game[524]=0;(void)xinput_submit_native(stock_game+1692,64);}
    }else if(p[0]==0x80){
        setword(328,word(328)&~(1u<<27));
        if(p[1]==1)usb_status81_native();
        else if(p[1]==2){stock_game[120]=3;stock_game[520]=1;handshake_reply(2);}
        else if(p[1]==3){handshake_reply(3);setword(328,word(328)|(1u<<27));if(word(332)&(1u<<17))setword(332,(word(332)&~(1u<<17))|(1u<<18));}
        else if(p[1]==5)setword(332,word(332)|(1u<<17));
    }
}
