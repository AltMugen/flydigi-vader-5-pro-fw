/* Size-only descriptor walk. No actual packet building/transmission.
 * Assumes well-formed fixed-width numeric templates and valid argv words.
 * Legacy 'bNN' resets the accumulated size, consuming NN argument words.
 */
#include <stdint.h>
static unsigned digits2(const char *s){return ((unsigned)(s[0]-'0')*10u+(unsigned)(s[1]-'0'));}
uint32_t native_format_size(const char *format,const uint32_t *args){
    uint32_t total=0;if(!format)return 0;
    for(;*format;++format){
        switch(*format){
        case '1':case '2':case '3':case '4':++args;total+=*format-'0';break;
        case 'A':++args;total+=6;break;
        case 'B':++args;break;
        case 'C':++args;total+=digits2(format+1)*10u+(unsigned)(format[3]-'0');format+=3;break;
        case 'H':++args;total+=2;break;
        case 'L':total+=*args++;break;
        case 'l':total+=*args+++1u;break;
        case 'b':total=digits2(format+1);args+=total;format+=2;break;
        case 'c':++args;total+=digits2(format+1);format+=2;break;
        default:break;
        }
    }
    return total;
}
