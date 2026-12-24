/* Natural source-only Switch report30/31 construction.
 * Allocator and send endpoints are explicit fixture boundaries in tests;
 * no actual USB/BT transport or physical device access is implemented here.
 */
#include <stdint.h>
extern uint8_t stock_game[];
extern const volatile uint8_t stock_switch_template[];
extern const volatile uint8_t stock_crc8_table[];
extern uint8_t *stock_alloc(unsigned size);
extern void stock_free(void *p);
extern unsigned stock_bt_send(const uint8_t *data,unsigned length);
extern unsigned xinput_submit_native(const uint8_t *report,unsigned length);
extern void companion_switch_imu_pack(uint8_t *report);

enum {
 HANDLE_LOW=88, CHANNEL_LOW=184, REPORT_ID=122, REPORT_TIMER=124,
 BATTERY_STATUS=125, STATUS_BYTES=789, STATUS_FLAG=516, EXTRA_FLAG=53,
 IMU_ENABLE=129, USB_ROUTE=520, BT_COUNT=452, EXT_TIMEOUT=364,
 EXT_SUPPLEMENT=4364, STANDARD_BYTES=49, EXT_BYTES=362, SUPPLEMENT_BYTES=312,
 FRAME_DATA=10, SUPPLEMENT_OFFSET=59, CRC_OFFSET=371
};
static inline uint8_t read8(unsigned off) {
    return *(volatile uint8_t *)(stock_game+off);
}
static inline void write8(unsigned off,uint8_t v) {
    *(volatile uint8_t *)(stock_game+off)=v;
}
static inline void increment_bt_count(void) {
    ++*(volatile uint32_t *)(stock_game+BT_COUNT);
}
static inline void le16(volatile uint8_t *p,unsigned v) {
    p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);
}

void switch_header_native(unsigned length,volatile uint8_t *out) {
    out[0]=2;out[1]=read8(HANDLE_LOW);out[2]=32;
    le16(out+3,length+5);le16(out+5,length+1);
    out[7]=read8(CHANNEL_LOW);out[8]=read8(CHANNEL_LOW+1);out[9]=0xa1;
}
static void copy_template(volatile uint8_t *out) {
    for(unsigned i=0;i<STANDARD_BYTES;++i)out[FRAME_DATA+i]=stock_switch_template[i];
}
static void fill_status(volatile uint8_t *out) {
    out[11]=read8(REPORT_TIMER);out[12]=read8(BATTERY_STATUS);
    for(unsigned i=0;i<9;++i)out[13+i]=read8(STATUS_BYTES+i);
    if(read8(STATUS_FLAG)) {
        out[14]|=0x80;
        if(read8(EXTRA_FLAG)==1)out[12]|=0x10;
    }
}

void switch_report30_native(void) {
    uint8_t *packet=stock_alloc(100);
    write8(REPORT_ID,0x31);
    switch_header_native(STANDARD_BYTES,packet);
    copy_template(packet);
    if(read8(IMU_ENABLE))companion_switch_imu_pack(packet);
    fill_status(packet);
    if(read8(USB_ROUTE)) {
        for(unsigned i=59;i<74;++i)((volatile uint8_t *)packet)[i]=0;
        ((volatile uint8_t *)packet)[10]=0x30;
        (void)xinput_submit_native(packet+10,64);
    } else {
        ((volatile uint8_t *)packet)[10]=0x30;
        (void)stock_bt_send(packet+1,(unsigned)((volatile uint8_t *)packet)[3]+4);
        increment_bt_count();
    }
    stock_free(packet);
}

void switch_report31_native(void) {
    uint8_t *packet=stock_alloc(400);
    switch_header_native(EXT_BYTES,packet);
    copy_template(packet);
    ((volatile uint8_t *)packet)[10]=0x31;
    fill_status(packet);
    companion_switch_imu_pack(packet);
    for(unsigned i=0;i<SUPPLEMENT_BYTES;++i)
        ((volatile uint8_t *)packet)[SUPPLEMENT_OFFSET+i]=read8(EXT_SUPPLEMENT+i);
    uint8_t crc=0;
    for(unsigned i=SUPPLEMENT_OFFSET;i<CRC_OFFSET;++i) {
        crc ^= ((volatile uint8_t *)packet)[i];
        for(unsigned bit=0;bit<8;++bit)
            crc=(uint8_t)((crc<<1)^((crc&128u)?7u:0u));
    }
    ((volatile uint8_t *)packet)[CRC_OFFSET]=crc;
    ((volatile uint8_t *)packet)[10]=0x31;
    (void)stock_bt_send(packet+1,CRC_OFFSET);
    increment_bt_count();
    *(volatile uint32_t *)(stock_game+EXT_TIMEOUT)=30;
    stock_free(packet);
}
