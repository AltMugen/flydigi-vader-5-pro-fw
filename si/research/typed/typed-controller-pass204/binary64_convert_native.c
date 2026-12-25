/* Native binary64 integer conversions and subnormal normalization. Integer
 * bit-level C, preserves stock observed saturation/wrap rather than invoking
 * compiler runtime conversion helpers. No actual ADC or clock operations. */
#include <stdint.h>
static unsigned count_leading32(uint32_t x){return x?__builtin_clz(x):32;}
unsigned native_clz64(uint64_t x){unsigned hi=(uint32_t)(x>>32),lo=(uint32_t)x;return hi?count_leading32(hi):(count_leading32(lo)|32u);}
int native_normalize_subnormal(uint64_t *mantissa){
    unsigned n=native_clz64(*mantissa);*mantissa<<=n-11;return 12-(int)n;
}
int native_normalize_subnormal_mul(uint64_t *mantissa){
    unsigned n=native_clz64(*mantissa);*mantissa<<=n-11;return 12-(int)n;
}
uint32_t native_fixdfsi(uint64_t x){
    unsigned hi=(uint32_t)(x>>32);int e=(int)((hi>>20)&2047u)-1023;unsigned negative=hi>>31;
    if(e<0)return 0;if(e>=32)return negative?0x80000000u:0x7fffffffu;
    uint64_t mantissa=(x&UINT64_C(0xfffffffffffff))|UINT64_C(0x10000000000000);
    uint32_t v=(uint32_t)(mantissa>>(52-e));return negative?0u-v:v;
}
uint32_t native_fixunsdfsi(uint64_t x){
    unsigned hi=(uint32_t)(x>>32);int e=(int)((hi>>20)&2047u)-1023;
    if((hi>>31)||e<0)return 0;if(e>31)return UINT32_MAX;
    uint64_t mantissa=(x&UINT64_C(0xfffffffffffff))|UINT64_C(0x10000000000000);
    return (uint32_t)(mantissa>>(52-e));
}
static uint64_t from_u32(uint32_t x){
    if(!x)return 0;unsigned e=31-count_leading32(x);
    return (((uint64_t)x<<(52-e))^UINT64_C(0x10000000000000))|((uint64_t)(e+1023)<<52);
}
uint64_t native_floatunsidf(uint32_t x){return from_u32(x);}
uint64_t native_floatsidf(int32_t x){uint32_t u=(uint32_t)x;if(x<0)return from_u32(0u-u)|UINT64_C(0x8000000000000000);return from_u32(u);}
