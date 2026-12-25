/* Native read-only Switch reply software for BT and USB packet layouts.
 * BT send is an observed intent only in the offline test. No radio, physical
 * motor, pairing, serial config or virtual SPI writes. Bounded valid read
 * lengths only/pure RAM. Original reserved data bytes retained. */
#include <stdint.h>
#include <stdbool.h>
extern uint8_t stock_game[];
extern const uint8_t stock_reply_base[],stock_reply_info[],stock_reply_mcu[];
extern void rumble_apply_native(void);
extern void stock_bt_send(const uint8_t *,unsigned);
static inline unsigned word(unsigned n){return *(uint32_t *)(stock_game+n);}
static inline void setword(unsigned n,unsigned v){*(uint32_t *)(stock_game+n)=v;}
void rumble_extract_native(const uint8_t *request){
    const uint8_t *p=request+(stock_game[520]?0:9);
    for(unsigned i=0;i<10;++i)stock_game[804+i]=p[i];
    rumble_apply_native();
}
void switch_reply_native(const uint8_t *request){
    unsigned cmd=stock_game[123];bool usb=stock_game[520]!=0;
    if(cmd==0x43)return;
    const uint8_t *a=request+(usb?11:20);
    uint8_t frame[59];uint8_t *p=frame+10;
    frame[0]=2;frame[1]=stock_game[88];frame[2]=32;frame[3]=54;frame[4]=0;frame[5]=50;frame[6]=0;frame[7]=stock_game[184];frame[8]=stock_game[185];frame[9]=161;
    stock_game[122]=49;
    const uint8_t *source=cmd==2?stock_reply_info:cmd==0x21?stock_reply_mcu:stock_reply_base;
    for(unsigned i=0;i<49;++i)p[i]=source[i];p[14]=cmd;
    bool rumble=false;
    switch(cmd){
    case 2:for(unsigned i=0;i<6;++i)p[19+i]=stock_game[649-i];break;
    case 3:if(a[0]==0x30||a[0]==0x31){stock_game[121]=a[0];if(!usb)setword(332,word(332)|(a[0]==0x31?8:2));}rumble=true;break;
    case 4:p[13]=0x83;break;
    case 6:if(usb&&!a[0])stock_game[528]=1;break; /* BT nonzero only scope */
    case 8:case 0x38:break;
    case 0x10:{
        unsigned addr=a[0]|((unsigned)a[1]<<8),len=a[4];*(uint16_t *)(stock_game+220)=addr;stock_game[126]=len;
        unsigned off=(uint16_t)(addr-0x6000),base=3444;
        if((addr&0x8000)&&(addr>>6)<=512){off=addr&255;base=1756;}
        if((base==1756&&off<64)||(base==3444&&off<=168)){
            p[13]=0x90;p[15]=a[0];p[16]=a[1];p[19]=len;
            for(unsigned i=0;i<len;++i)p[20+i]=stock_game[base+off+i];
        }else p[15]=3;
        rumble=true;break;
    }
    case 0x21:
        if(!usb&&a[0]==0x21){stock_game[127]=a[2];if(a[2]==4)for(unsigned i=0;i<8;++i)p[15+i]=stock_game[4364+i];}rumble=true;break;
    case 0x22:
        if(!usb){if(!a[0])stock_game[532]=0;else if(a[0]==1&&stock_game[121]==0x31){setword(332,word(332)|1);stock_game[532]=1;}}
        rumble=true;break;
    case 0x48:rumble=true;break;
    default:p[15]=3;break;
    }
    p[1]=stock_game[124];p[2]=stock_game[125];
    for(unsigned i=0;i<9;++i)p[3+i]=stock_game[789+i];
    if(stock_game[516]){p[4]|=128;if(word(336)!=4)p[2]|=16;}
    if(usb){for(unsigned i=0;i<49;++i)stock_game[1692+i]=p[i];stock_game[524]=1;}
    else{stock_bt_send(frame+1,58);setword(452,word(452)+1);}
    if(rumble)rumble_extract_native(request);
}
