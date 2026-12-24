/* Diagnostic application startup RAM composition.
 * Original live-frame sections, not a full boot implementation.
 * External storage is a synthetic initialized record boundary. */
#include <stdint.h>
extern uint8_t stock_game[],stock_config[];
extern const uint8_t stock_identity_template[],stock_identity_name[];
extern int stock_config_read(unsigned,void*,unsigned);
extern void *stock_memcpy(void*,const void*,unsigned),*stock_memset(void*,int,unsigned);
extern uint8_t stock_identity_export[];
void __attribute__((noinline)) boot_export_identity_native(void){(void)stock_memcpy(stock_identity_export,stock_game+632,6);}
extern void startup_input_native(void),boot_record104_native(void),boot_virtual_spi_native(void),boot_record123_native(void),boot_transport_native(void);
void boot_identity_native(void){
    uint8_t *g=stock_game;
    stock_memcpy(g+620,stock_config+196,6);
    stock_memcpy(g+644,g+620,6);
    stock_memcpy(g+740,stock_identity_template,16);
    g[64]=21;
    stock_memcpy(g+1376,stock_identity_name,21);
    stock_memcpy(g+632,g+644,6);
    g[636]=(uint8_t)(g[648]+34);g[637]=(uint8_t)(g[649]+34);
    boot_export_identity_native();
}
static void defaults(void){
    uint8_t *g=stock_game;
    *(uint32_t *)(g+328)=0;*(uint32_t *)(g+332)=0;
    g[92]=18;g[504]=0;*(uint16_t *)(g+150)=0;g[99]=0;*(uint16_t *)(g+152)=0;
    g[436]=0;g[47]=1;*(uint32_t *)(g+288)=0;g[96]=0;g[41]=0;*(uint16_t *)(g+154)=0;
    g[48]=0;g[324]=0;g[88]=0;*(uint32_t *)(g+336)=0;g[156]=0;
    g[22]=160;g[43]=15;g[536]=g[340]=g[224]=g[120]=g[532]=0;
    g[27]=4;stock_config[0]=0;g[107]=25;g[512]=1;g[344]=g[49]=0;g[464]=1;
    for(unsigned i=28;i<34;i++)g[i]=0;
    g[304]=g[308]=g[312]=0;
    g[34]=184;
}
static void restore_records(void){
    uint8_t *g=stock_game;uint8_t pair[88],cal[54];
    (void)stock_config_read(126,g+1324,52);
    if(g[1324]!=85)stock_memset(g+1324,0,52);
    stock_memcpy(g+5890,g+1328,16);stock_memcpy(g+5906,g+1344,16);
    (void)stock_config_read(116,pair,22);
    stock_memcpy(g+772,pair,16);stock_memcpy(g+626,pair+16,6);
    (void)stock_config_read(119,pair,88);
    for(unsigned j=0;j<4;j++)stock_memcpy(g+2444+22*j,pair+22*j,22);
    (void)stock_config_read(120,pair,4);
    int slot=-1;
    if(pair[0]!=83){g[92]=18;g[42]=g[41]=0;slot=1;}
    else{
        g[92]=pair[1];g[42]=pair[2];g[41]=pair[3];
        switch(g[92]){
        case 15:slot=g[41]?3:2;if(!g[41])g[42]=0;break;
        case 18:slot=1;break;
        case 19:slot=0;break;
        default:break;
        }
    }
    if(slot>=0){stock_memcpy(g+772,g+2444+22*(unsigned)slot,16);stock_memcpy(g+626,g+2460+22*(unsigned)slot,6);}
    switch(g[92]){
    case 15:g[43]=g[41]?15:1;break;
    case 18:break;
    case 19:g[43]=3;break;
    case 20:g[43]=15;break;
    default:g[92]=18;g[43]=15;break;
    }
    boot_record123_native();
    (void)stock_config_read(118,cal,54);
    g[15]=cal[0]==83;
    if(g[15])for(unsigned j=0;j<4;j++){
        ((uint16_t *)(g+658))[j]=(uint16_t)(cal[26+2*j]|(uint16_t)cal[27+2*j]<<8);
        ((uint16_t *)(g+666))[j]=(uint16_t)(cal[34+2*j]|(uint16_t)cal[35+2*j]<<8);
        ((uint16_t *)(g+674))[j]=(uint16_t)(cal[42+2*j]|(uint16_t)cal[43+2*j]<<8);
    }
    (void)stock_config_read(117,g+156,2);g[14]=0;g[50]=1;
}
void boot_ram_startup_native(void){
    startup_input_native();boot_record104_native();
    *(uint32_t *)(stock_game+360)=*(uint32_t *)(stock_game+288);
    boot_virtual_spi_native();
    defaults();restore_records();boot_transport_native();
}
