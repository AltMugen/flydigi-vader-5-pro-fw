#include <stdint.h>
extern uint8_t mem_7310[],mem_2960[];
extern void ext_1e026fa_0(void),ext_1e02ac4_0(void),ext_1e02b18_0(void),ext_1e02bda_0(void),ext_1e02da0_0(void);
#define REG(a) (*(volatile uint32_t*)(a))
__attribute__((noinline,used)) void lift_1e02dd0(unsigned ticks){volatile uint32_t *p=(volatile uint32_t*)(mem_7310+388);*p=ticks;while(*p){} }
__attribute__((noinline,used)) void lift_1e02de2(void){REG(0x1e5000)|=0x4000;REG(0x1e5008)&=~0x4000u;REG(0x1e500c)|=0x4000;lift_1e02dd0(1);REG(0x1e5000)&=~0x4000u;REG(0x1e5008)&=~0x4000u;lift_1e02dd0(1);}
__attribute__((noinline,used)) uintptr_t lift_1e02e08(void){REG(0x1e5014)&=~0x4000u;REG(0x1e5010)&=~0x4000u;REG(0x1e5008)|=0x4000;REG(0x1e500c)|=0x4000;return 0x1e5008;}
__attribute__((noinline,used)) uintptr_t lift_1e02e20(void){ext_1e026fa_0();ext_1e02ac4_0();ext_1e02b18_0();ext_1e02bda_0();ext_1e02da0_0();if((int16_t)REG(0x1e5004)<0){REG(mem_2960+96)=1;}else{REG(mem_2960+96)=0;lift_1e02de2();}return lift_1e02e08();}
