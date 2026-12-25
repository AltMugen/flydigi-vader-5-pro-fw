#include <stdint.h>
#include <stdbool.h>
bool si_switch_rumble_decode_b(uint8_t *history, uint8_t p[4])
{
    uint8_t b0 = p[0], b1 = p[1], b2 = p[2], b3 = p[3];
    unsigned even = b1 & 0xfeu;
    bool accepted = false;

    if (even < 3 || (b0 & 3)) {
        if (b0 == 3 && b1 == 24) {
            *history = (uint8_t)((*history << 1) ^ 128);
            return true;
        }
        if (b0 == 26 && b1 == 24) return true;
        if (b0 == 194) {
            if (b1 == 3) return true;
            if (b1 == 0 && b2 == 15) {
                p[1] = 170;
                return true;
            }
        }
    } else if (even <= 200) {
        if (b0 == 128) accepted = b1 != 140 && b1 != 56;
        else if (b0 == 124) accepted = (b1 | 32u) != 56;
        else accepted = !(b0 == 120 && b1 == 24);
    }

    /* The original writes byte 3 to its shared history before range checks. */
    *history = b3;
    if ((uint8_t)(b3 - 65u) > 49) { *history=0; return accepted; }
    if (b2 == 64 && b3 == 82) {
        *history = 36;
        return true;
    }
    if ((b2 == 64 || b2 == 51 || b2 == 3) && b3 == 114) {
        *history = 100;
        return true;
    }
    if (accepted) return true;
    if (b3 == 96) { *history=0; return false; }
    *history = (uint8_t)((b3 - 64u) * 2u);
    return true;
}

static bool mask_has(uint32_t mask,unsigned bit)
{
    return bit<32 && (mask&(1u<<bit))!=0;
}

static bool switch_a_high_accept(unsigned hf,unsigned even,uint8_t b0,uint8_t b1)
{
    if((hf&3)||even<2)return false;
    if(hf==0 || hf>287 || even>200)return false;
    if(even<=32)return hf==240;
    unsigned index=hf-136u;
    if(index<=28 && mask_has(0x11111111,index))return false;
    index=hf-104u;
    if(index<=28){
        if(mask_has(0x10101111,index))return false;
        if(index==16)return even==88;
    }
    index=hf-256u;
    if(index<=24&&mask_has(0x01101001,index))return false;
    index=hf-224u;
    if(index<=24&&mask_has(0x01001001,index))return false;
    if(hf==12||hf==24||hf==100)return false;
    return !(b0==128&&b1==140);
}

static bool switch_a_transform(uint8_t *history,uint8_t v)
{
    *history=(uint8_t)((v<<1)^128u);
    return true;
}

bool si_switch_rumble_decode_a(uint8_t *history,uint8_t p[4])
{
    unsigned hf=p[0] | ((p[1]&1u)<<8);
    unsigned even=p[1]&0xfeu;
    if((hf&3)||even<2){
        if(p[0]==3&&p[1]==24)return switch_a_transform(history,*history);
        if(p[0]==26&&p[1]==24)return true;
        if(p[0]==194){
            if(p[1]==3)return true;
            if(p[1]==0&&p[2]==15){p[1]=170;return true;}
        }
    }else if(switch_a_high_accept(hf,even,p[0],p[1]))return true;

    uint8_t low=p[2]&0x7f, tail=p[3];
    *history=tail;
    if(tail<65||tail>114||low==0)return false;
    if(p[2]==90&&tail==87){*history=46;return true;}
    if(p[2]==64&&tail==82){*history=36;return true;}
    if((p[2]==51||p[2]==64||p[2]==3)&&tail==114){*history=100;return true;}

    if(tail>=79&&tail<=109){
        if(tail==87){
            if(low==75||low==71)return switch_a_transform(history,tail);
            return false;
        }
        if(tail==91){
            if(low==23||low==27)return switch_a_transform(history,tail);
            return false;
        }
        if(low==23&&tail==90){*history=52;return true;}
        return false;
    }

    if(tail==67&&low==54)return false;
    if(low>=49&&low<=103){
        /* 55-entry byte jump table at 0x1e055d4, grouped by target. */
        if(low<=55)return tail<=74&&switch_a_transform(history,tail);
        if(low==60||low==62||low==66||low==67||low>=93)return false;
        return switch_a_transform(history,tail);
    }
    if(low==1&&tail>74)return false;
    return switch_a_transform(history,tail);
}

extern uint8_t stock_game[];extern uint8_t stock_history_a,stock_history_b;
extern unsigned rumble_update_native(unsigned,unsigned);
bool rumble_decode_a_native(uint8_t p[4]){return si_switch_rumble_decode_a(&stock_history_a,p);}
bool rumble_decode_b_native(uint8_t p[4]){return si_switch_rumble_decode_b(&stock_history_b,p);}
void rumble_apply_native(void){uint8_t *g=stock_game;if(g[312])return;g[130]=0;bool a,b;if(g[520]){a=rumble_decode_a_native(g+806);g[130]=a;b=rumble_decode_a_native(g+810);}else{a=rumble_decode_b_native(g+806);g[130]=a;b=rumble_decode_b_native(g+810);}if(a){if(!g[30])g[30]=20;else if(g[30]<=4&&!g[28])g[30]+=5;g[32]=255;g[130]=255;}if(b){if(!g[31])g[31]=20;else if(g[31]<=4&&!g[29])g[31]+=5;g[33]=255;}rumble_update_native(a?255:0,b?255:0);}
