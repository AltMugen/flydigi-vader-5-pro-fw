/* Native established CID1 signalling for valid bounded packets. External
 * transport/timer/USB/reset actions are explicit synthetic intent boundaries
 * in diagnostics, not real connection or hardware operations. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern const uint8_t stock_cancel_descriptor[],stock_event_channel[];
extern void *stock_memcpy(void *,const void *,unsigned);
extern void *stock_memset(void *,int,unsigned);
extern void stock_bt_send(const uint8_t *,unsigned),stock_delay_ticks(unsigned);
extern void stock_cancel_pair_timer(const void *,unsigned),stock_disconnect(void),stock_usb_clear(void),stock_post(const void*,unsigned,unsigned,unsigned);
static inline unsigned read16(const uint8_t*p){return p[0]|((unsigned)p[1]<<8);}
static inline void write16(uint8_t*p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static uint32_t get32(const uint8_t*p)
{return (uint32_t)read16(p)|((uint32_t)read16(p+2)<<16);}
static void put32(uint8_t*p,uint32_t v)
{write16(p,(uint16_t)v);write16(p+2,(uint16_t)(v>>16));}
static void emit(uint8_t*p,uint8_t*packet,size_t len )
{
    stock_bt_send(packet+1,len-1);
    put32(p+452,get32(p+452)+1u);
}
static void signal_header(uint8_t*p,uint8_t*packet,uint8_t seq)
{packet[1]=p[88];packet[7]=1;packet[8]=0;packet[10]=seq;}
static uint16_t allocate_cid(uint8_t*p)
{
    uint16_t n=(uint16_t)(read16(p+176)+1u);
    if(n>255)n=68;
    write16(p+176,n);return n;
}
/* 0x1e0fb10: stock signal connection request. Unknown PSM happens to
 * retain the template's HID control service (17). */
__attribute__((noinline)) void link_connect_native(unsigned psm)
{
    uint8_t*p=stock_game;
    uint16_t cid=allocate_cid(p);
    uint8_t packet[]={2,50,32,12,0,8,0,1,0,2,2,4,0,17,0,64,0};
    packet[1]=p[88];packet[10]=++p[89];
    if(psm==1||psm==17||psm==19)packet[13]=(uint8_t)psm;
    write16(packet+15,cid);emit(p,packet,sizeof packet);
}
/* 0x1e107e2: configuration request after accepted connection. */
__attribute__((noinline)) void link_config_native(unsigned psm)
{
    uint8_t*p=stock_game;
    uint8_t packet[]={2,50,32,16,0,12,0,1,0,4,1,8,0,64,0,0,0,1,2,48,0};
    signal_header(p,packet,++p[89]);
    switch(psm){
    case 1:stock_memcpy(packet+13,p+180,2);break;
    case 3:stock_memset(packet+13,0,2);break;
    case 17:stock_memcpy(packet+13,p+182,2);break;
    case 19:stock_memcpy(packet+13,p+184,2);break;
    default: break;
    }
    packet[19]=32;packet[20]=3;
    emit(p,packet,sizeof packet);
}
/* 0x1e10bf4 and 0x1e11ab0..0x1e11dd6: incoming connection request. */
static void connection_request(uint8_t*p,uint8_t*f )
{
    uint16_t local=allocate_cid(p),psm=read16(p+190);f[8]=0;
    unsigned mode;
    if(psm==1){
        p[100]=1;stock_memcpy(p+180,f+14,2);write16(p+178,local);mode=1;
    }else if(psm==17){
        p[100]=17;stock_memcpy(p+182,f+14,2);write16(p+186,local);p[101]=1;mode=17;
    }else if(psm==19){
        if(p[101]==1)stock_cancel_pair_timer(stock_cancel_descriptor,0);
        p[100]=19;stock_memcpy(p+184,f+14,2);write16(p+188,local);mode=19;
    }else mode=p[100];
    uint8_t packet[]={2,50,32,16,0,12,0,1,0,3,1,8,0,64,0,65,0,0,0,0,0};
    signal_header(p,packet,p[93]);
    switch(mode){
    case 1:stock_memcpy(packet+15,p+180,2);break;
    case 3:stock_memset(packet+15,0,2);break;
    case 17:stock_memcpy(packet+15,p+182,2);break;
    case 19:stock_memcpy(packet+15,p+184,2);break;
    default:break;
    }
    write16(packet+13,local);emit(p,packet,sizeof packet);
    stock_delay_ticks(1);
    link_config_native(p[100]);
}
/* 0x1e111ec and successful response tail 0x1e118ee..0x1e12034. */
static void connection_response(uint8_t*p,uint8_t*f )
{
    f[8]=0;
    if(f[16]){p[102]=3;write16(p+218,5);return;}
    put32(p+328,get32(p+328)&~0x100000u);
    unsigned peer=0,cid=0;
    switch(p[100]){
        case 1:peer=180;cid=178;break;
        case 17:peer=182;cid=186;break;
        case 19:peer=184;cid=188;break;
    }
    if(peer){stock_memcpy(p+peer,p+190,2);write16(p+cid,read16(p+176));}
    link_config_native(p[100]);
}
static void config_request(uint8_t*p,uint8_t*f )
{
    f[8]=0;uint16_t local=read16(p+190);
    unsigned peer=local==read16(p+186)?182:local==read16(p+188)?184:180;
    uint8_t packet[]={2,50,32,18,0,14,0,1,0,5,1,10,0,64,0,0,0,0,0,1,2,160,2};
    signal_header(p,packet,p[93]);stock_memcpy(packet+13,p+peer,2);
    emit(p,packet,sizeof packet);
}
static void config_response(uint8_t*p,uint8_t*f )
{
    f[8]=0;
    if(p[101]!=1&&p[100]==17){p[100]=19;link_connect_native(19);p[103]=1;}
    const uint16_t local=read16(p+190);
    if(local==read16(p+186)){p[103]=1;return;}
    if(local!=read16(p+188)||p[103]!=1)return;
    if(p[101]==1&&!(p[324]&1)){p[324]=1;stock_memset(p+772,1,16);}
    p[103]=2;p[488]=1;p[444]=1;p[101]=p[102]=0;write16(p+218,0);
    if((get32(p+328)&0x8080u)==0x8080u){put32(p+328,get32(p+328)&~0x80u);stock_usb_clear();}
}
static void disconnect_request(uint8_t*p,uint8_t*f )
{
    f[8]=0;stock_memcpy(p+192,f+14,2);
    uint8_t packet[]={2,50,32,12,0,8,0,1,0,7,1,4,0,71,0,70,0};
    signal_header(p,packet,p[93]);stock_memcpy(packet+13,p+190,4);emit(p,packet,sizeof packet);
    const uint16_t peer=read16(p+192);
    if(peer==read16(p+182)){
        stock_disconnect();
        uint32_t flags=get32(p+328);
        if(p[224]==0){
            p[444]=p[440]=p[488]=0;
            if(flags&0x80000u){put32(p+328,flags|0x20000000u);p[104]=1;p[105]=10;}
            else p[496]=1;
        }else if(flags&0x80u){put32(p+500,2);stock_post(stock_event_channel,0x400002,0,0);}
    }else if(peer==read16(p+180)&&p[101]!=1){
        write16(p+176,63);p[100]=17;link_connect_native(17);
    }
}
static void info_request(uint8_t*p,uint8_t*f )
{
    if(f[10]<2)return;
    const uint8_t type2[]={2,50,32,16,0,12,0,1,0,11,2,8,0,2,0,0,0,128,2,0,0};
    const uint8_t type3[]={2,50,32,20,0,16,0,1,0,11,2,12,0,3,0,0,0,6,0,0,0,0,0,0,0};
    uint8_t packet[25];size_t n;
    if(f[12]==2){n=sizeof type2;stock_memcpy(packet,type2,n);}
    else if(f[12]==3){n=sizeof type3;stock_memcpy(packet,type3,n);}
    else return;
    signal_header(p,packet,p[93]);emit(p,packet,n);
}
void acl_l2cap_native(uint8_t*f,unsigned n)
{
    uint8_t*p=stock_game;
    if(n<14)return;
    if(f[0]!=p[88]||read16(f+6)!=1)return;
    stock_memcpy(p+216,f+6,2);p[93]=f[9];stock_memcpy(p+190,f+12,2);
    switch(f[8]){
    case 2:if(n<16)return;connection_request(p,f);break;
    case 3:if(n<17)return;connection_response(p,f);break;
    case 4:config_request(p,f);break;
    case 5:config_response(p,f);break;
    case 6:if(n<16)return;disconnect_request(p,f);break;
    case 10:info_request(p,f);break;
    default:break;
    }
    return;
}
