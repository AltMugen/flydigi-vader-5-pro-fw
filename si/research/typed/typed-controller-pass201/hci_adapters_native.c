/* Native caller adapter ABI, creates a software packet intent only through
 * the separately verified variadic source. No connection is opened/closed. */
#include <stdint.h>
extern uint8_t stock_game[];
extern const uint8_t stock_create_descriptor[],stock_disconnect_descriptor[];
extern unsigned native_hci_encode(const void *,...);
unsigned native_create_connection(void){
    *(uint32_t *)(stock_game+328)&=~(1u<<20);
    unsigned mode=stock_game[92],packet=0x3306,clock=0,repetition=0;
    if(mode==15){packet=0xcc18;clock=0xe433;repetition=1;}
    else if(mode==19)packet=0x3318;
    return native_hci_encode(stock_create_descriptor,(uint32_t)(uintptr_t)(stock_game+626),packet,repetition,0u,clock,1u);
}
unsigned native_disconnect(void){return native_hci_encode(stock_disconnect_descriptor,(unsigned)stock_game[88],0x13u);}
