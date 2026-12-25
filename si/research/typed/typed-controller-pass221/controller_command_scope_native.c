/* Diagnostic-only software RAM and response-intent subset of 105-entry
 * command table. No actual command submission, allocation, or hardware. */
#include <stdint.h>
extern uint8_t command_state[],command_config[];
extern const char command_formats[];
extern void *memcpy(void *,const void *,unsigned);
extern unsigned native_command_strlen(const uint8_t *);
unsigned native_command_le16(const uint8_t *p,unsigned offset){p+=offset;return p[0]|((unsigned)p[1]<<8);}
unsigned native_command_le24(unsigned a,unsigned b,unsigned c){return (a&255)|((b&255)<<8)|((c&255)<<16);}
static inline __attribute__((always_inline)) uint16_t get16(const uint8_t*p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static inline __attribute__((always_inline)) uint32_t get32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline __attribute__((always_inline)) void put16(uint8_t*p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline __attribute__((always_inline)) void put32(uint8_t*p,unsigned v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
typedef struct {uintptr_t format;uint32_t a,b;} Intent;
unsigned native_command_scope(unsigned code,const uint8_t *data,Intent *intent){
    uint8_t *s=command_state,*c=command_config;unsigned fmt=0,a=0,b=0;
    switch(code){
    case 3077:case 3089:case 3130:case 3135:case 3181:break;
    case 3081:fmt=34;a=(s[0]>>1)&1;break;
    case 3082:s[0]=(s[0]&~2u)|((data[0]&1)<<1);break;
    case 3085:fmt=156;break;
    case 3090:fmt=31;break;
    case 3091:{unsigned n=native_command_strlen(data)+1;if(n>32)return 3;memcpy(s+7,data,n);break;}
    case 3093:a=native_command_le16(data,0);put16(s+72,a);fmt=31;break;
    case 3094:put16(s+72,native_command_le16(data,0));break;
    case 3096:put16(s+62,native_command_le16(data,0));break;
    case 3099:a=get16(s+64);b=get16(s+66);fmt=156;break;
    case 3100:put16(s+64,native_command_le16(data,0));put16(s+66,native_command_le16(data,2));break;
    case 3101:a=get16(s+68);b=get16(s+70);fmt=156;break;
    case 3102:put16(s+68,native_command_le16(data,0));put16(s+70,native_command_le16(data,2));break;
    case 3103:fmt=34;a=s[0]&1;break;
    case 3104:s[0]=(s[0]&~1u)|(data[0]&1);break;
    case 3107:fmt=40;a=get32(s+84);break;
    case 3108:put32(s+84,native_command_le24(data[0],data[1],data[2]));break;
    case 3109:fmt=34;a=get16(s+74);break;
    case 3110:put16(s+74,native_command_le16(data,0));break;
    case 3111:case 3112:case 3127:fmt=37;a=native_command_le16(data,0);break;
    case 3117:fmt=152;a=native_command_le16(data,0);b=8;break;
    case 3118:case 3119:case 3121:return 2;
    case 3123:put16(c+147,native_command_le16(data,0));c[149]=data[2];c[150]=0;put16(c+151,native_command_le16(data,3));put16(c+153,native_command_le16(data,5));break;
    case 3126:fmt=164;a=native_command_le16(data,0);break;
    case 3128:fmt=34;a=s[91];break;
    case 3129:fmt=160;a=s[92];b=(uintptr_t)(s+88);break;
    case 3139:s[0]=(s[0]&~4u)|((data[0]&1)<<2);break;
    case 3141:s[0]=(s[0]&~0x30u)|((data[0]&3)<<4);break;
    case 3142:break;
    case 3143:s[0]=(s[0]&~8u)|((data[0]&1)<<3);break;
    case 3157:fmt=34;a=c[129]&1;break;
    case 3158:c[129]=(c[129]&~1u)|(data[0]!=0);break;
    case 3160:fmt=34;break;
    case 3092:case 3098:case 3154:return 3; /* excluded complex operations */
    default:return 0;
    }
    intent->format=(uintptr_t)(command_formats+fmt);intent->a=a;intent->b=b;return 1;
}
