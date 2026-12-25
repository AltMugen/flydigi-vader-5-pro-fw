/* Native established HID incoming path, only matched handle and already
 * established channel. Pure RAM report parsing and verified rumble closure;
 * external send intent captured only. No actual output or connection. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
extern void stock_bt_send(const uint8_t *,unsigned);
extern void *stock_memcpy(void *,const void *,unsigned);
extern unsigned rumble_update_native(unsigned,unsigned);
extern void rumble_apply_native(void),switch_reply_native(const uint8_t *);
static inline unsigned read16(const uint8_t*p){return p[0]|((unsigned)p[1]<<8);}
void hid_handshake_native(unsigned value){
    uint8_t*g=stock_game;uint8_t packet[9]={g[88],32,5,0,1,0,g[182],g[183],(uint8_t)value};
    stock_bt_send(packet,9);++*(uint32_t *)(g+452);
}
void acl_hid_native(const uint8_t *f,unsigned n){
    uint8_t*g=stock_game;unsigned cid=read16(f+6);if(n<14||f[0]!=g[88]||cid==1||cid==read16(g+178))return;
    stock_memcpy(g+216,f+6,2);g[93]=f[9];stock_memcpy(g+190,f+12,2);
    if(cid==read16(g+186)){
        if(f[8]==21)g[496]=1;
        else if((f[8]&0xa0)!=0xa0)hid_handshake_native(f[8]==65&&f[9]==4&&g[92]==19?2:0);
        return;
    }
    if(cid!=read16(g+188))return;
    g[488]=1;if(f[8]!=0xa2)return;
    unsigned report=f[9];
    if(g[92]==19){
        if(report!=3||(g[312]&1))return;
        unsigned left=(uint8_t)((unsigned)f[13]*255u/100u),right=(uint8_t)((unsigned)f[14]*255u/100u);
        g[58]=stock_config[105]=left;g[59]=stock_config[106]=right;
        rumble_update_native(left,right);if(f[13])g[30]=30;if(f[14])g[31]=30;return;
    }
    switch(report){
    case 1:g[123]=f[19];g[520]=0;if(g[444])switch_reply_native(f);break;
    case 17:{unsigned len=(uint8_t)(f[2]+4);g[60]=len;stock_memcpy(g+2632,f,len);g[332]|=0x80;break;}
    case 16:stock_memcpy(g+804,f+9,10);rumble_apply_native();break;
    default:break;
    }
}
