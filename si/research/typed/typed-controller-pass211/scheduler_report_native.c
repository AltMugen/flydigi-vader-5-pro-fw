/* Typed real scheduler report packet construction; synthetic allocation and
 * submission intents are explicit boundaries, never real USB or radio. */
#include <stdint.h>
extern volatile unsigned char game[];
extern unsigned char *fixture_alloc(unsigned);
extern void fixture_free(unsigned char*);
extern void capture_bt_submit(const unsigned char*,unsigned);
extern void capture_usb_submit(const unsigned char*,unsigned);
void native_scheduler_report_header(unsigned length,unsigned char *p){
    p[0]=2;p[1]=game[88];p[2]=32;
    unsigned outer=length+5,inner=length+1;
    p[3]=(uint8_t)outer;p[4]=(uint8_t)(outer>>8);p[5]=(uint8_t)inner;p[6]=(uint8_t)(inner>>8);
    p[7]=game[184];p[8]=game[185];p[9]=161;
}
void native_scheduler_report63(void){
    unsigned char *p=fixture_alloc(100);
    game[122]=12;native_scheduler_report_header(12,p);p[10]=63;
    for(unsigned i=0;i<11;++i)p[11+i]=game[1565+i];
    if(game[520])capture_usb_submit(p+1,(uint8_t)(p[3]+4));
    else{capture_bt_submit(p+1,p[3]+4u);++*(volatile uint32_t*)(game+452);}
    fixture_free(p);*(volatile uint32_t*)(game+364)=30;
}
void native_scheduler_report16(void){
    unsigned char *p=fixture_alloc(50);
    native_scheduler_report_header(16,p);
    for(unsigned i=0;i<16;++i)p[10+i]=game[1628+i];
    capture_bt_submit(p+1,p[3]+4u);++*(volatile uint32_t*)(game+452);
    fixture_free(p);*(volatile uint32_t*)(game+364)=30;
}
