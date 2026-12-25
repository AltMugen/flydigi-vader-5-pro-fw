/* Bounded descriptor argument packing, matching the original software
 * format walker, not an actual packet transfer. Valid decimal lengths only. */
#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
unsigned native_format_pack(uint8_t *out,const char *format,const uint32_t *argv){
    uint8_t *p=out;unsigned variable=0;
    while(*format){unsigned ch=(uint8_t)*format++;unsigned width=0;
        switch(ch){
        case '1':case '2':case '3':case '4':width=ch-'0';break;
        case 'H':width=2;break;
        case 'l':width=1;break;
        case 'A':memcpy(p,(const void*)(uintptr_t)*argv++,6);p+=6;break;
        case 'L':variable=*argv++;break;
        case 'B':memcpy(p,(const void*)(uintptr_t)*argv++,variable);p+=variable;break;
        case 'C':{unsigned n=(unsigned)(format[0]-'0')*100+(unsigned)(format[1]-'0')*10+(unsigned)(format[2]-'0');format+=3;memcpy(p,(const void*)(uintptr_t)*argv++,n);p+=n;break;}
        case 'c':{unsigned n=(unsigned)(format[0]-'0')*10+(unsigned)(format[1]-'0');format+=2;memcpy(p,(const void*)(uintptr_t)*argv++,n);p+=n;break;}
        case 'b':{unsigned n=(unsigned)(format[0]-'0')*10+(unsigned)(format[1]-'0');format+=2;while(n--)*p++=(uint8_t)*argv++;break;}
        default:break;
        }
        if(width){uint32_t v=*argv++;for(unsigned i=0;i<width;i++)*p++=(uint8_t)(v>>(8*i));}
    }
    return (unsigned)(p-out);
}
