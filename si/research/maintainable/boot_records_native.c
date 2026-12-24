/* Startup record parsing and virtual SPI RAM defaults, all config reads
 * are external fixture boundaries in the independent offline test. */
#include <stdint.h>
extern uint8_t stock_game[],stock_config[];
extern const uint8_t stock_serial_fallback[],stock_spi_factory[],stock_spi_tail[];
extern int stock_config_read(unsigned,void *,unsigned);
extern void *stock_memcpy(void *,const void *,unsigned);
void boot_record104_native(void){
    uint8_t record[382];
    (void)stock_config_read(104,record,sizeof(record));
    stock_memcpy(stock_game+5368,record+2,380);
}
void boot_serial_native(void){
    uint8_t record[16];
    (void)stock_config_read(125,record,sizeof(record));
    const uint8_t *serial=record[0]==53?record+1:stock_serial_fallback;
    for(unsigned i=0;i<13;i++)stock_game[695+i]=serial[i];
}
void boot_virtual_spi_native(void){
    uint8_t *g=stock_game;
    boot_serial_native();
    (void)stock_config_read(122,g+3444,192);
    if(g[3572]!=80&&g[3573]!=253)stock_memcpy(g+3444,stock_spi_factory,192);
    for(unsigned i=0;i<13;i++)g[3524+i]=g[695+i];
    for(unsigned i=0;i<64;i++)g[1756+i]=255;
    for(unsigned i=0;i<48;i++)g[1772+i]=stock_spi_tail[i];
}
void boot_record123_native(void){
    uint8_t record[24];
    (void)stock_config_read(123,record,sizeof(record));
    unsigned valid=record[0]==85;
    stock_config[0]=valid&&record[2]<=8?record[2]:0;
    stock_game[46]=valid&&record[5]==198?198:255;
    stock_game[27]=4;stock_game[34]=184;
}
void boot_transport_native(void){
    uint8_t*g=stock_game;
    g[440]=g[444]=0;
    uint16_t *state=(uint16_t *)(g+176);state[0]=63;
    for(unsigned i=1;i<7;i++)state[i]=0;
    g[88]=48;g[89]=g[90]=g[91]=0;
    *(uint32_t *)(g+448)=0;*(uint32_t *)(g+452)=0;
}
