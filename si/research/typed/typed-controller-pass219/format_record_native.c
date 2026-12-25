/* Header modifier parser followed by previously qualified bounded descriptor
 * byte packer. All fields are ordinary RAM; no real transmission. */
#include <stdint.h>
extern unsigned native_format_pack(uint8_t *,const char *,const uint32_t *);
void native_format_record(uint8_t *record,const char *format,const uint32_t *argv){
    for(;;){unsigned c=(uint8_t)*format;
        switch(c){
        case 'e':record[0]=(uint8_t)(*argv++|4u);break;
        case 'E':record[1]=(uint8_t)(*argv++|4u);break;
        case 'v':record[2]=(uint8_t)*argv++;break;
        case 'V':record[3]=(uint8_t)*argv++;break;
        case 'M':record[4]=(uint8_t)*argv++;break;
        case 'P':record[5]|=1;break;
        case 'D':record[5]|=2;break;
        case 'S':record[5]|=4;break;
        case 'G':record[5]|=8;break;
        case 'A':record[5]|=16;break;
        default:record[6]=3;record[7]=3;*(uint16_t*)(record+8)=(uint16_t)native_format_pack(record+24,format,argv);return;
        }
        ++format;
    }
}
