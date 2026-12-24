/* Post-controller ready startup software-only portions. The original SPI/
 * GPIO/IRQ setup between scopes is deliberately not replayed or replaced. */
#include <stdint.h>
extern uint8_t stock_game[],stock_config[],stock_spi_rx[],stock_spi_tx[];
extern const uint8_t stock_user_name[],stock_btstack_name[],stock_btmain_name[];
extern void *stock_memset(void*,int,unsigned);
extern void profile_table_validate_native(const uint8_t*),profile_index_build_native(void),startup_input_native(void);
extern int stock_task_create(uint32_t,const uint8_t*);
extern void stock_event_post(const void*,unsigned,unsigned,unsigned);
void boot_spi_prepare_native(void){
    uint8_t *g=stock_game;
    stock_config[92]=3;stock_config[105]=stock_config[106]=0;
    stock_memset(g+944,0,24);
    *(uint32_t *)(g+276)=0x1e03ee6;
    stock_memset(stock_spi_rx,0,32);stock_memset(stock_spi_tx,0,32);
}
void boot_post_callbacks_native(void){
    uint8_t*g=stock_game;
    g[376]=1;
    uint32_t *cb=(uint32_t *)(g+260);
    cb[1]=0x1e0436e;cb[0]=0x1e03f2a;cb[2]=0x1e031b2;cb[3]=0x1e03dbc;
    profile_table_validate_native(stock_config+213);
    stock_memset(g+2988,0,148);
    for(unsigned j=0;j<6;j++)stock_memset(g+3636+36*j,0,36);
    g[3122]=1;profile_index_build_native();
    g[131]=0;stock_memset(g+724,255,16);startup_input_native();
    (void)stock_task_create(0x1e0a76e,stock_user_name);
    stock_event_post(stock_user_name,0x400001,0,0);
    (void)stock_task_create(0x1e1311c,stock_btstack_name);
    (void)stock_task_create(0x1e0b4c6,stock_btmain_name);
    stock_event_post(stock_btmain_name,0x400001,0,0);
}
