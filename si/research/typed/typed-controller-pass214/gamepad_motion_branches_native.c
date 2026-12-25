/* Remaining live-frame mapped motion and action dispatch islands.
 * Ordinary software math and exact branch selectors, no physical motion. */
#include <stdint.h>
extern volatile unsigned char game[],config[];
extern void profile_curve_native(int16_t*,int16_t*,int32_t);
unsigned native_gamepad_action_route(unsigned op){
    switch(op){
    case 0:game[109]=0;return 0;
    case 1:game[109]=0;game[108]=1;game[113]=0;return 1;
    case 2:return 2;
    case 4:return 4;
    case 6:return 5;
    case 8:return 6;
    default:return 3;
    }
}
unsigned native_gamepad_gate14(int16_t *x){
    if(config[247]==14&&config[255]==0){*x=0;return 1;}
    return 0;
}
static void motion_raw(int16_t pair[2]){
    pair[0]=(int8_t)game[3003];pair[1]=(int8_t)game[3006];
    profile_curve_native(&pair[0],&pair[1],(int8_t)game[3009]);
}
void native_gamepad_motion11(int16_t pair[2],const int8_t *entry){
    motion_raw(pair);
    pair[0]=(int16_t)((int32_t)pair[0]*(int8_t)config[250]/80+entry[262]);
    pair[1]=(int16_t)((int32_t)pair[1]*(int8_t)config[251]/80+entry[263]);
}
void native_gamepad_motion_scale(int16_t pair[2],const int8_t *entry){
    motion_raw(pair);
    pair[0]=(int16_t)((int32_t)pair[0]*entry[262]/80);
    pair[1]=(int16_t)((int32_t)pair[1]*entry[263]/80);
}
void native_gamepad_motion_scale_alt(int16_t pair[2],const int8_t *scale){
    motion_raw(pair);
    pair[0]=(int16_t)((int32_t)pair[0]*scale[-1]/80);
    pair[1]=(int16_t)((int32_t)pair[1]*scale[0]/80);
}
