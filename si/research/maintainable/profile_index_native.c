/* Profile table startup validation and index build. Original RAM layout,
 * ordinary C, no persistent-storage access. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[],stock_config[];
extern void *stock_memset(void *,int,unsigned);
typedef struct {uint8_t source,type,arguments[6];} LongEntry;
typedef struct {uint8_t source,type,arg_a,arg_b;} ShortEntry;
_Static_assert(sizeof(LongEntry)==8 && sizeof(ShortEntry)==4,"profile entry ABI");
static inline LongEntry *longs(void){return (LongEntry *)(stock_config+256);}
static inline ShortEntry *shorts(void){return (ShortEntry *)(stock_config+376);}
static inline void clear_index(void){for(unsigned j=0;j<6;j++)stock_game[3027+j]=255;}
void __attribute__((noinline)) profile_table_init_native(void){
    stock_memset(stock_config+213,255,900);
    clear_index();stock_game[3034]=0;
}
void profile_table_validate_native(const uint8_t *magic){
    if(magic[0]!=253||(magic[1]!=187&&magic[1]!=204))profile_table_init_native();
}
static unsigned append_index(unsigned count,unsigned i){
    if(count<6)stock_game[3027+count++]=(uint8_t)i;
    return count;
}
static void find_modifier(void){
    stock_game[3064]=255;
    for(unsigned i=0;i<60;i++)if(shorts()[i].type==6){stock_game[3064]=shorts()[i].source;return;}
}
void profile_index_build_native(void){
    uint8_t *g=stock_game;LongEntry *l=longs();ShortEntry *s=shorts();
    for(unsigned j=0;j<6;j++)stock_memset(g+3636+36*j,0,36);
    g[3033]=0;for(unsigned j=0;j<3;j++)((uint16_t *)(g+3058))[j]=0;
    if(stock_config[228]>=4)stock_config[228]=0;
    clear_index();unsigned count=0;
    if(stock_config[214]==187){
        for(unsigned j=0;j<15;j++)if(l[j].type==34)count=append_index(count,j);
        for(unsigned j=0;j<15;j++)if(l[j].type==11)count=append_index(count,j);
        find_modifier();return;
    }
    for(unsigned j=0;j<15;j++)if((l[j].type==34||l[j].type==11)&&l[j].source>=32&&l[j].source<=43)count=append_index(count,j);
    for(unsigned j=0;j<15;j++)if(l[j].type==34&&l[j].source<=31)count=append_index(count,j);
    for(unsigned j=0;j<15;j++)if(l[j].type==11&&l[j].source<=31&&l[j].source!=10&&l[j].source!=12)count=append_index(count,j);
    for(unsigned j=0;j<15;j++)if(l[j].type==11&&(l[j].source==10||l[j].source==12))count=append_index(count,j);
    for(unsigned j=0;j<15;j++)if(l[j].type==15&&l[j].source<=31){(void)append_index(count,j);break;}
    for(unsigned j=0;j<3;j++)g[3124+2*j]=255;
    count=0;
    for(unsigned j=0;j<60;j++)if(s[j].type==50&&(int8_t)s[j].source<=31&&count<3){
        g[3124+2*count]=s[j].source;g[3125+2*count]=s[j].arg_a;count++;
    }
    stock_memset(g+1248,255,36);stock_memset(g+1088,0,32);
    for(unsigned j=0;j<60;j++)if(s[j].type==8&&s[j].source>=32&&s[j].source<=43&&!(s[j].arg_a&0x60)&&!(s[j].arg_b&0x60)){
        unsigned p=1248+3u*(s[j].source-32u);g[p]=s[j].arg_a;g[p+1]=s[j].arg_b;g[p+2]=0;
    }
    for(unsigned j=0;j<60;j++)if(s[j].type==4){g[3034]=1;break;}
    find_modifier();
}
