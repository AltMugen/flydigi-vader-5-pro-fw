/* Startup record normalization after explicit read boundaries. No actual
 * NV access, generation, update, persistence or peripheral operations. */
#include <stdint.h>
extern volatile unsigned char game[],config[];
static void copy_to(volatile uint8_t *dst,const uint8_t*src,unsigned n){for(unsigned i=0;i<n;++i)dst[i]=src[i];}
unsigned native_boot_name(int length,const uint8_t*record){
    if(length<0)return 0;
    for(unsigned i=0;i<32;++i)config[164+i]=0;
    unsigned n=length<32?(unsigned)length:32;
    copy_to(config+164,record,n);
    if(length>=32)config[195]=0;
    return 0;
}
unsigned native_boot_pair_defaults(int length){
    if(length<0){config[205]=136;config[206]=136;}return 0;
}
unsigned native_boot_setting601(void){game[1062]=10;return 0;}
unsigned native_boot_two_values(int length,const uint8_t*record){
    if(length<1){game[1061]=6;game[1060]=22;}
    else{game[1061]=record[0];game[1060]=record[1];}
    return 0;
}
unsigned native_boot_runtime_defaults(int length,uint8_t value){
    game[1086]=length<0?7:value;
    game[1056]=30;game[1058]=30;game[1057]=game[1060];game[1059]=127;
    *(volatile uint16_t*)(game+1084)=330;
    *(volatile uint32_t*)(game+1080)=22282420u;
    return 0;
}
unsigned native_boot_address_check(int length,const uint8_t*record){
    if(length!=6)return 0;
    unsigned allzero=1,allff=1;
    for(unsigned i=0;i<6;++i){allzero&=record[i]==0;allff&=record[i]==255;}
    return !allzero&&!allff;
}
unsigned native_boot_address_check_current(void){
    for(unsigned i=0;i<6;++i)if(game[614+i]!=255)return 1;
    return 0;
}
unsigned native_boot_address_copy(const uint8_t*record){copy_to(config+196,record,6);return 0;}
unsigned native_boot_calibration_copy(int length,const uint8_t*record){
    if(length>=1)copy_to(config+48,record,9);
    return 0;
}
