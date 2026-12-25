#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
extern unsigned native_record_key_copy(uint8_t *,const uint8_t *);
extern void native_record_key_pair(const uint8_t *);
extern uint8_t record_config[],record_keys[];
/* Diagnostic reply descriptors only. No callback invocation.
 * Return 0=no reply, 1=reply, 2=out-of-range/unknown callback boundary.
 * Fields: opcode,format offset,status, first value, next value/payload. */
unsigned native_record_control_scope(unsigned opcode,const uint8_t *in,uint32_t *intent){
 unsigned selector=opcode&0xffff03ffu;
 if(selector<1||selector>52)return 0;
 unsigned fmt=0,status=0,a=0,b=0,c=0;
 switch(selector){
 case 1:memcpy(record_config,in,8);break;
 case 2:fmt=124;a=*(uint16_t *)(record_config+66);b=record_config[64];break;
 case 3:fmt=227;a=(uintptr_t)(record_config+34);break;
 case 4:case 48:case 49:case 50:return 0;
 case 5:memcpy(record_config+14,in,6);break;
 case 7:fmt=34;a=record_config[68];break;
 case 10:return 2;
 case 11:case 12:status=12;break;
 case 13:case 37:case 38:fmt=148;status=selector==13?12:0;a=1;b=opcode;opcode=15;break;
 case 15:fmt=34;a=record_config[147];break;
 case 21:{uint8_t data[5];status=native_record_key_copy(data,in);fmt=250;a=((unsigned)in[0]|(unsigned)in[1]<<8)&0x0fff;for(unsigned i=0;i<5;++i)((uint8_t *)&intent[4])[i]=data[i];break;}
 case 28:fmt=227;a=(uintptr_t)(record_config+56);break;
 case 30:break;
 case 35:fmt=156;a=*(uint16_t *)record_keys;b=*(uint16_t *)(record_keys+2);break;
 case 36:native_record_key_pair(in);break;
 case 47:fmt=256;a=251;b=2120;c=251;intent[6]=2120;break;
 default:return 0;
 }
 intent[0]=opcode;intent[1]=fmt;intent[2]=status;intent[3]=a;
 if(selector!=21){intent[4]=b;intent[5]=c;}
 return 1;
}
/* Pre-call intent for packed input records. No callee execution. */
unsigned native_packed_record_scope(const uint8_t *in,uint8_t *out){
 unsigned raw=*(const uint16_t *)in,sel=raw&0xffff03ffu;
 if(raw==1030){memcpy(out,in+4,2);out[2]=in[8];return 1;}
 switch(sel){
 case 6:memcpy(out,in+4,15);return 2;
 case 8:memcpy(out,in+4,32);return 3;
 case 9:memcpy(out,in+4,32);return 4;
 case 10:{uint32_t v=*(const uint32_t *)(in+4);if(v){*(uint32_t *)out=v;return 5;}return 6;}
 case 25:*(uint32_t *)out=*(const uint32_t *)(in+4);return 7;
 case 26:memcpy(out,in+4,2);memcpy(out+2,in+8,16);return 8;
 case 27:memcpy(out,in+4,2);return 9;
 case 37:case 38:*(uint32_t *)out=raw;return 10;
 case 131:memcpy(out,in+4,2);out[2]=in[8];return 11;
 case 132:memcpy(out,in+4,2);memcpy(out+2,in+8,2);return 12;
 default:return 0;
 }
}
extern uint8_t key_table[];
void native_key_table_record(uint8_t *out,unsigned index){
 out[0]=(uint8_t)index;if(index<4)memcpy(out+1,key_table+(index&1)*6,6);
}
