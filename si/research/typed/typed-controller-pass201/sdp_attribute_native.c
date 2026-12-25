/* Native SDP attribute reply and continuation renderer; only synthetic
 * bounded descriptor reads and captured packet intent, no radio. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern const uint8_t stock_sdp_descriptors[];
extern void *stock_memcpy(void *,const void *,unsigned);
extern void stock_bt_send(const uint8_t *,unsigned);
static inline unsigned read16(const uint8_t*p){return p[0]|((unsigned)p[1]<<8);}
static inline void write16(uint8_t*p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline uint32_t get32(const uint8_t*p){return *(const uint32_t*)p;}
static inline void put32(uint8_t*p,uint32_t v){*(uint32_t*)p=v;}
static void emit(const uint8_t*p,unsigned n){stock_bt_send(p+1,n-1);put32(stock_game+452,get32(stock_game+452)+1);}
uint8_t *sdp_header_native(uint8_t*packet,uint16_t length,uint8_t kind)
{
    uint8_t*p=stock_game;
    packet[0]=2;packet[1]=p[88];packet[2]=32;
    write16(packet+3,length);write16(packet+5,(uint16_t)(length-4));
    stock_memcpy(packet+7,p+180,2);packet[9]=kind;stock_memcpy(packet+10,p+196,2);
    uint16_t parameter=(uint16_t)(length-9);
    packet[12]=(uint8_t)(parameter>>8);packet[13]=(uint8_t)parameter;
    if(p[94]==255){
        uint16_t count=(uint16_t)(length-12);
        packet[14]=(uint8_t)(count>>8);packet[15]=(uint8_t)count;
        packet[length+4]=0;
    }else{
        uint16_t count=(uint16_t)(length-14),next=read16(p+198);
        packet[14]=(uint8_t)(count>>8);packet[15]=(uint8_t)count;
        packet[length+2]=2;packet[length+3]=(uint8_t)(next>>8);packet[length+4]=(uint8_t)next;
    }
    return packet;
}
static bool descriptor_copy(uint8_t*packet,uint32_t address,unsigned offset,unsigned len)
{
    if(address<(uint32_t)(uintptr_t)stock_sdp_descriptors)return false;
    stock_memcpy(packet,(const void *)(uintptr_t)(address+offset),len);return true;
}
/* 0x1e10914..0x1e10b1e: stock SDP attribute renderer and continuation
 * counters. The uninitialized/invalid-pointer stock paths are rejected
 * before copying source data in this offline reconstruction. */
void sdp_attribute_native(uint16_t service,unsigned kind)
{
    uint8_t*p=stock_game;
    if(kind!=5&&kind!=7)return;
    uint8_t packet[100];
    if(p[94]){
        uint16_t total=read16(p+202),offset=read16(p+198);
        uint32_t address=get32(p+456);
        if((unsigned)offset+64u<=(unsigned)total+2u){
            p[94]=2;write16(p+200,offset);write16(p+198,(uint16_t)(offset+64u));
            sdp_header_native(packet,78,(uint8_t)kind);
            if(!descriptor_copy(packet+16,address,offset,64))return;
            emit(packet,83);
        }else{
            /* Stock permits offset == total+1 (two trailing bytes).
             * At total+2 it zero-extends -1 before adding 2, yielding
             * 65537 iterations with an 8-bit index: nonterminating. */
            if((unsigned)offset>(unsigned)total+1u)return;
            const int remaining=(int)total-(int)offset;
            unsigned length=(unsigned)(remaining+15);
            if(length+5u>sizeof packet)return;
            p[94]=255;write16(p+200,offset);
            sdp_header_native(packet,(uint16_t)length,(uint8_t)kind);
            if(!descriptor_copy(packet+16,address,offset,(unsigned)(remaining+3)))return;
            emit(packet,length+5u);
        }
        return;
    }
    write16(p+200,0);write16(p+198,0);p[94]=1;
    unsigned descriptor=0,total=0;bool selected=false;
    if(p[92]==18||p[92]==19){
        const bool xbox=p[92]==19;
        if(kind==5){
            if(service==18){descriptor=xbox?1101:385;total=xbox?130:140;selected=true;}
            else if(service==9233){descriptor=xbox?531:3;total=xbox?567:379;selected=true;}
        }else{
            if(service==1){descriptor=xbox?528:0;total=xbox?703:525;selected=true;}
            else if(service==18){descriptor=xbox?1098:382;total=xbox?133:143;selected=true;}
            else if(service==9233){descriptor=xbox?528:0;total=xbox?570:382;selected=true;}
        }
    }
    if(selected){put32(p+456,(uint32_t)(uintptr_t)stock_sdp_descriptors+descriptor);write16(p+202,(uint16_t)total);}
    write16(p+198,64);sdp_header_native(packet,78,(uint8_t)kind);
    if(kind==5){
        if(!descriptor_copy(packet+16,get32(p+456),0,64))return;
    }else{
        total=read16(p+202);packet[16]=0x36;packet[17]=(uint8_t)(total>>8);packet[18]=(uint8_t)total;
        if(!descriptor_copy(packet+19,get32(p+456),3,61))return;
    }
    emit(packet,83);return;
}
/* Scoped whole-return ACL router when the incoming handle and CID are the
 * already established SDP channel; no other channel or persistent paths. */
extern const uint8_t stock_sdp_wire[];
void acl_sdp_route_native(uint8_t *f,unsigned n){
    uint8_t*p=stock_game;
    if(f[0]!=p[88]||read16(f+6)!=read16(p+178)||read16(f+6)==1)return;
    p[216]=f[6];p[217]=f[7];p[93]=f[9];p[190]=f[12];p[191]=f[13];p[196]=f[9];p[197]=f[10];
    unsigned op=f[8],len=0;uint8_t packet[27];const uint8_t *data=0;
    if(op==2){
        f[8]=0;unsigned service=read16(f+(f[12]!=10?16:18));
        if(service==1){data=stock_sdp_wire+1548;len=18;}
        else if(service==18){data=stock_sdp_wire+1134;len=14;}
        else if(service==9233){data=stock_sdp_wire+1120;len=14;}
        if(data){packet[0]=2;packet[2]=32;packet[3]=(uint8_t)(len+4);packet[4]=0;packet[5]=(uint8_t)len;packet[6]=0;stock_memcpy(packet+9,data,len);len+=9;}
        else{len=19;stock_memcpy(packet,stock_sdp_wire+1674,len);}
    }else if(op==6){
        f[8]=0;unsigned service=read16(f+16);if(!service)service=read16(f+18);
        if(f[n-3]!=2&&!f[n-1])p[94]=0;
        if(service==1||service==18||service==9233){sdp_attribute_native(service,7);return;}
        len=20;stock_memcpy(packet,stock_sdp_wire+1999,len);
    }else if(op==4){
        if(!f[21+f[20]])p[94]=0;unsigned service=f[16]|((unsigned)f[14]<<8);
        if(service==257||service==256)sdp_attribute_native(service==257?18:9233,5);
        return;
    }else return;
    packet[1]=p[88];packet[7]=p[180];packet[8]=p[181];packet[10]=f[9];packet[11]=f[10];emit(packet,len);
}
