/* Scoped Main/SI identification and cached model record. Persistence is
 * an external interface; tests supply a synthetic read/write fixture. */
#include <stdint.h>
extern uint8_t stock_game[],stock_config[];
extern int stock_config_read(unsigned,void *,unsigned);
extern int stock_config_write(unsigned,const void *,unsigned);
extern void *stock_memset(void *,int,unsigned);
extern void *stock_memcpy(void *,const void *,unsigned);
extern unsigned board_checksum_native(const uint8_t *);
extern void board_frame_init_native(volatile uint8_t *,unsigned);
extern unsigned board_finish_reply_native(uint8_t *);

void board_load_model_native(void) {
    if (stock_game[284]) return;
    uint8_t *record=stock_game+1120;
    if (stock_config_read(21,record,32)!=32) {
        stock_memset(record,0,32);
        record[16]=128;
    } else if (record[16]>=146) record[16]=128;
    stock_game[284]=1;
}
unsigned board_model_native(void) {
    if (!stock_game[284]) board_load_model_native();
    return stock_game[1136];
}

void identify_route_native(const uint8_t *frame,unsigned length) {
    if (!frame || length!=32 || frame[0]!=0x5a || frame[1]!=0xa5 ||
        frame[3]!=32 || board_checksum_native(frame+2)!=frame[31] ||
        frame[2]!=0x23) return;
    unsigned version=(unsigned)frame[4]|((unsigned)frame[5]<<8);
    *(uint16_t *)(stock_config+4)=(uint16_t)(version?version:0x7121);
    unsigned model=frame[6];
    if (model<146) {
        if (!stock_game[284]) board_load_model_native();
        if (stock_game[1136]!=model) {
            stock_game[1136]=(uint8_t)model;
            (void)stock_config_write(21,stock_game+1120,32);
        }
    }
    stock_memcpy(stock_game+682,frame+7,13);
    uint8_t reply[32];
    board_frame_init_native(reply,0x23);
    reply[4]=5;reply[5]=0x36;reply[6]=0;
    (void)board_finish_reply_native(reply);
}
