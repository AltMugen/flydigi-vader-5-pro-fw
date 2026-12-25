#include <stdint.h>
extern uint8_t cleanup_records[],board_config[];
/* Diagnostic markers and caller argument intents, no callbacks. */
unsigned native_teardown_find(uint32_t *intent){
 for(unsigned i=0;i<2;++i){uint8_t *p=cleanup_records+144*i;if(*(uint16_t *)(p+88)&&(p[80]&8)){intent[0]=(uintptr_t)p;return 1;}}
 return 0;
}
unsigned native_teardown_handles(uint8_t *p,uint32_t *intent){
 unsigned timer=*(uint16_t *)(p+12);if(timer){intent[0]=timer;return 1;}
 timer=*(uint16_t *)(p+10);if(timer){intent[0]=timer;return 2;}
 uint32_t ptr=*(uint32_t *)(p+20);if(ptr){intent[0]=ptr;return 3;}
 uint8_t *owner=*(uint8_t **)(p+116);
 if(owner&&*(uint32_t *)(owner+256)){intent[0]=(uintptr_t)owner;intent[1]=*(uint32_t *)(owner+256);return 4;}
 intent[0]=(uintptr_t)p;intent[1]=p[1];return 5;
}
unsigned native_teardown_gate(uint8_t *p,unsigned drained,uint32_t *intent){
 unsigned flags=*(uint32_t *)(p+80);
 if(!drained){intent[0]=2;return 1;}
 if(flags&0x200000){p[4]=1;*(uint32_t *)(p+80)=0;return 2;}
 if(flags&2){*(uint32_t *)(p+80)=flags&~2u;p[4]=1;intent[0]=5;intent[1]=31540748;intent[2]=0;intent[3]=*(uint16_t *)(p+88);intent[4]=p[1];return 3;}
 if(flags&1){p[4]=1;*(uint32_t *)(p+80)=flags&~1u;intent[0]=*(uint32_t *)(p+116);intent[1]=p[1];intent[2]=0;intent[3]=1;return 4;}
 return 5;
}
unsigned native_teardown_empty(uint8_t *p,uint32_t *intent){
 uint8_t *owner=*(uint8_t **)(p+116);if(!owner||*(uint8_t **)(owner+232)!=owner+232)return 0;intent[0]=40;return 1;
}
unsigned native_teardown_detach(uint8_t *p,uint32_t *intent){
 intent[0]=*(uint32_t *)(p+116);*(uint32_t *)(p+116)=0;return 1;
}
unsigned native_teardown_reset(uint8_t *p,uint32_t *intent){
 *(uint32_t *)(p+80)=0;*(uint16_t *)(p+88)=0;*(uint32_t *)(p+116)=0;p[4]=0;intent[0]=(board_config[146]>>3)&7;return 1;
}
