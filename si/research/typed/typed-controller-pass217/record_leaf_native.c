/* Standalone bounded record initialization, byte permutation and slot lookup. */
#include <stdint.h>
void native_sha_context_init(uint32_t *p){
    p[0]=0x6a09e667u;p[1]=0xbb67ae85u;p[2]=0x3c6ef372u;p[3]=0xa54ff53au;p[4]=0x510e527fu;p[5]=0x9b05688cu;p[6]=0x1f83d9abu;p[7]=0x5be0cd19u;p[72]=p[73]=p[74]=0;
}
void native_permute16(uint8_t *p){
    uint8_t x[16];for(unsigned i=0;i<16;i++)x[i]=p[i];
    p[0]=x[8];p[1]=x[11];p[2]=x[12];p[3]=x[15];p[4]=x[2];p[5]=x[1];p[6]=x[6];p[7]=x[5];p[8]=x[10];p[9]=x[9];p[10]=x[14];p[11]=x[13];p[12]=x[0];p[13]=x[7];p[14]=x[4];p[15]=x[3];
}
extern uint8_t slot_records[];
unsigned native_slot_lookup(uintptr_t pointer){
    int32_t offset=(int32_t)(pointer-(uintptr_t)(slot_records+368));int32_t index=offset/180;uint32_t mask=1u<<index;
    for(unsigned i=0;i<3;i++)if(slot_records[5108+i]==mask)return i;return 255;
}
