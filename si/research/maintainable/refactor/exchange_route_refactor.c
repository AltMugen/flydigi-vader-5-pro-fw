/* Scoped Main/SI normal exchange command. Other commands are not implemented. */
#include <stdint.h>
extern uint8_t stock_game[],stock_config[];
extern unsigned board_checksum_native(const uint8_t *);
extern uint8_t *board_flag_update_native(void);
extern unsigned board_exchange_native(void);
extern void *stock_memcpy(void *,const void *,unsigned);
void exchange_route_native(const uint8_t *frame,unsigned length) {
    if (!frame || length!=32) return;
    if (frame[0]!=0x5a || frame[1]!=0xa5 || frame[3]!=32) return;
    if (board_checksum_native(frame+2)!=frame[31]) return;
    if (frame[2]!=0x24) return;
    board_flag_update_native();
    if (stock_game[92]==18) {
        stock_config[105]=stock_game[58];
        stock_config[106]=stock_game[59];
    }
    stock_memcpy(stock_game+944,frame+4,24);
    (void)board_exchange_native();
}
