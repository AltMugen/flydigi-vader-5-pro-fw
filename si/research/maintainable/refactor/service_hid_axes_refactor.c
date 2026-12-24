/* Normal complete-return paths for service modes11 and19. Mode11 reaches
 * the ordinary front then returns; mode19 constructs a 16-byte RAM report.
 * No actual transport is invoked by these stock service branches. */
#include <stdint.h>
extern uint8_t stock_game[];
extern void service_normal_front_native(void);
extern void *stock_memcpy(void *,const void *,unsigned);
static inline void put_le16(uint8_t *p,uint16_t v) {
    p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);
}
void __attribute__((noinline)) service_mode19_report_native(void) {
    uint8_t *g=stock_game,*out=g+1692;
    uint32_t bits=*(uint32_t *)(g+288),mapped=0;
    static const uint8_t map[12]={3,1,0,2,4,5,16,17,6,7,8,9};
    for (unsigned i=0;i<12;i++)
        if (bits&(1u<<i)) mapped|=1u<<map[i];
    out[0]=1;
    const uint16_t *axis=(const uint16_t *)(g+650);
    put_le16(out+1,axis[0]);put_le16(out+3,(uint16_t)~axis[1]);
    put_le16(out+5,axis[2]);put_le16(out+7,(uint16_t)~axis[3]);
    put_le16(out+9,(uint16_t)g[12]<<2);
    put_le16(out+11,(uint16_t)g[13]<<2);
    out[13]=g[11]==15?0:(uint8_t)(g[11]+1);
    put_le16(out+14,(uint16_t)mapped);
    stock_memcpy(g+1628,out,16);
}
void service_hid_native(void) {
    unsigned mode=stock_game[92];
    if (mode!=11 && mode!=19) return;
    service_normal_front_native();
    if (stock_game[92]==19) service_mode19_report_native();
}
