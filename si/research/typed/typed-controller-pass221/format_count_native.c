/* Standalone format character-count routines. They do not emit text,
 * perform I/O or call a console. Bounded initialized format and argv only. */
#include <stdint.h>
unsigned native_count_decimal(const char **cursor){unsigned v=0;const char *p=*cursor;while((unsigned)(uint8_t)*p-'0'<10){v=v*10+(unsigned)(*p++-'0');}*cursor=p;return v;}
unsigned native_count_text(const char *text,int width,unsigned flags){(void)flags;unsigned n=0;while(text[n])n++;return width>0&&(unsigned)width>n?(unsigned)width:n;}
unsigned native_count_numeric(uint32_t value,unsigned base,unsigned sign,int width,unsigned flags,unsigned alphabet){
    (void)flags;(void)alphabet;unsigned n=0;uint32_t x=value;if(base==10&&sign&&(int32_t)value<0){n++;x=0u-value;}
    do{n++;x/=base;}while(x);return width>0&&(unsigned)width>n?(unsigned)width:n;
}
extern const char null_text[];
unsigned native_format_count(const char *fmt,const uint32_t *args){
    unsigned total=0;
    while(*fmt){if(*fmt!='%'){total++;fmt++;continue;}++fmt;if(!*fmt)break;if(*fmt=='%'){total++;fmt++;continue;}
        unsigned flags=0;if(*fmt=='-'){flags=1;fmt++;}while(*fmt=='0'){flags|=2;fmt++;}int width=-1;if((unsigned)(uint8_t)*fmt-'0'<10)width=(int)native_count_decimal(&fmt);
        if(*fmt=='.'){fmt++;if((unsigned)(uint8_t)*fmt-'0'<10){(void)native_count_decimal(&fmt);}else if(*fmt=='*'){args++;fmt++;}}
        unsigned ch=(uint8_t)*fmt;if(!ch)break;
        if(ch=='l'){
            ch=(uint8_t)*++fmt;
            if(ch=='l'){ch=(uint8_t)*++fmt;if(ch=='d'||ch=='u'){total+=native_count_numeric(args[0],10,ch=='d',width,flags,97);args+=2;fmt++;continue;}}
            if(ch=='d'||ch=='u'||ch=='x'){total+=native_count_numeric(*args++,ch=='x'?16:10,ch=='d',width,flags,97);fmt++;continue;}
        }else if(ch=='L'){
            if(fmt[1]=='X'){total+=native_count_numeric(*args++,16,0,width,flags,65);fmt+=2;continue;}
        }else if(ch=='s'){const char*p=(const char*)(uintptr_t)*args++;total+=native_count_text(p?p:null_text,width,flags);fmt++;continue;}
        else if(ch=='c'){char text[2]={(char)*args++,0};total+=native_count_text(text,width,flags);fmt++;continue;}
        else if(ch=='d'||ch=='u'||ch=='p'||ch=='x'||ch=='X'){total+=native_count_numeric(*args++,(ch=='d'||ch=='u')?10:16,ch=='d',width,flags,ch=='X'?65:97);fmt++;continue;}
        fmt++;
    }
    return total;
}
