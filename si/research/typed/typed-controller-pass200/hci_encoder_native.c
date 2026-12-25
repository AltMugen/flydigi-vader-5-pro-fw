/* Native variadic ABI for the original HCI descriptor encoder. Only valid
 * bounded descriptor/argument domains tested. The transport slot is an
 * explicit captured software intent, never a radio operation. */
#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>
typedef struct { uint16_t opcode,pad;const char *format; } Descriptor;
_Static_assert(offsetof(Descriptor,format)==4,"native descriptor ABI");
extern void *stock_memcpy(void *,const void *,unsigned);
extern void *stock_memset(void *,int,unsigned);
extern unsigned stock_strlen(const char *);
extern void (*stock_hci_send_slot)(unsigned,const uint8_t *,unsigned);
unsigned native_hci_encode(const Descriptor *desc,...){
    va_list ap;va_start(ap,desc);uint8_t packet[256];unsigned n=3,variable=0;
    packet[0]=(uint8_t)desc->opcode;packet[1]=(uint8_t)(desc->opcode>>8);
    for(const char*f=desc->format;*f;++f){
        unsigned len=0,mode=0;
        switch(*f){
        case '1':len=1;mode=1;break;case '2':case 'H':len=2;mode=1;break;case '3':len=3;mode=1;break;case '4':len=4;mode=1;break;
        case 'B':len=6;mode=2;break;case 'D':len=8;mode=3;break;case 'E':len=240;mode=3;break;case 'P':len=16;mode=3;break;case 'N':len=248;mode=4;break;
        case 'L':mode=5;break;case 'Y':len=1;mode=5;break;
        case 'X':variable*=4;len=variable;mode=3;break;case 'V':case 'Z':len=variable;mode=3;break;default:continue;
        }
        if(len>256-n){va_end(ap);return 0;}
        uint32_t v=va_arg(ap,uint32_t);
        if(mode==1){for(unsigned j=0;j<len;++j)packet[n+j]=(uint8_t)(v>>(8*j));}
        else if(mode==2){const uint8_t*p=(const uint8_t*)(uintptr_t)v;for(unsigned j=0;j<len;++j)packet[n+j]=p[len-1-j];}
        else if(mode==3){if(len)stock_memcpy(packet+n,(const void*)(uintptr_t)v,len);}
        else if(mode==4){const char*p=(const char*)(uintptr_t)v;unsigned k=stock_strlen(p);if(k>len)k=len;stock_memcpy(packet+n,p,k);stock_memset(packet+n+k,0,len-k);}
        else {variable=v;if(*f=='Y')packet[n]=(uint8_t)v;}
        n+=len;
    }
    va_end(ap);packet[2]=(uint8_t)(n-3);stock_hci_send_slot(1,packet,n);return n;
}
