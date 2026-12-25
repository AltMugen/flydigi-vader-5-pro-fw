/* Standalone byte arithmetic transform on synthetic buffers. No pairing,
 * radio, credentials or hardware interface. */
#include <stdint.h>
extern const uint8_t byte_exp[256],byte_log[256];
void native_byte_mix16(uint8_t *p){for(unsigned i=0;i<16;i+=2){unsigned a=p[i],b=p[i+1];p[i]=(uint8_t)(2*a+b);p[i+1]=(uint8_t)(a+b);}}
void native_byte_permute16(uint8_t *p){uint8_t t[16];for(unsigned i=0;i<16;i++)t[i]=p[i];p[0]=t[8];p[1]=t[11];p[2]=t[12];p[3]=t[15];p[4]=t[2];p[5]=t[1];p[6]=t[6];p[7]=t[5];p[8]=t[10];p[9]=t[9];p[10]=t[14];p[11]=t[13];p[12]=t[0];p[13]=t[7];p[14]=t[4];p[15]=t[3];}
void native_byte_block(uint8_t *p,const uint8_t *schedule,unsigned extra){
    uint8_t original[16];for(unsigned i=0;i<16;i++)original[i]=p[i];
    for(unsigned round=0;round<8;round++){
        if(extra&&round==2)for(unsigned i=0;i<16;i++)p[i]=(uint8_t)((0x9999u&(1u<<i))?p[i]^original[i]:p[i]+original[i]);
        for(unsigned i=0;i<16;i++)p[i]=(uint8_t)((0x9999u&(1u<<i))?p[i]^schedule[i]:p[i]+schedule[i]);
        for(unsigned i=0;i<16;i++)p[i]=(0x9999u&(1u<<i))?byte_exp[p[i]]:byte_log[p[i]];
        for(unsigned i=0;i<16;i++)p[i]=(uint8_t)((0x9999u&(1u<<i))?p[i]+schedule[16+i]:p[i]^schedule[16+i]);
        for(unsigned j=0;j<3;j++){native_byte_mix16(p);native_byte_permute16(p);}native_byte_mix16(p);schedule+=32;
    }
    for(unsigned i=0;i<16;i++)p[i]=(uint8_t)((0x9999u&(1u<<i))?p[i]^schedule[i]:p[i]+schedule[i]);
}
