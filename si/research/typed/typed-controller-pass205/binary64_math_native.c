/* Integer significand implementation of finite IEEE-754 binary64 add/mul.
 * Explicit guard/round/sticky and round-to-nearest-even; no floating helper
 * dependencies. Non-finite results preserve observed stock NaN precedence and payload. */
#include <stdint.h>
#define SIGN UINT64_C(0x8000000000000000)
#define HIDDEN UINT64_C(0x10000000000000)
#define FRAC (HIDDEN-1)
#define INF UINT64_C(0x7ff0000000000000)
typedef struct { uint64_t sig; int exponent; } finite_parts;
static finite_parts unpack(uint64_t u){
    int exp=(int)((u>>52)&2047); uint64_t sig=u&FRAC;
    if(exp)return (finite_parts){sig|HIDDEN,exp-1023};
    exp=-1022;
    if(sig)while(sig<HIDDEN){sig<<=1;--exp;}
    return (finite_parts){sig,exp};
}
static uint64_t shift_sticky(uint64_t x,unsigned n){
    if(!n)return x;
    if(n>=64)return x!=0;
    return (x>>n)|((x<<(64-n))!=0);
}
/* x carries 3 rounding bits with the hidden bit at position55. */
static uint64_t pack(uint64_t sign,uint64_t x,int e){
    if(!x)return sign;
    if(e< -1022){x=shift_sticky(x,(unsigned)(-1022-e));e=-1022;}
    unsigned tail=x&7;uint64_t sig=x>>3;
    if(tail>4||(tail==4&&(sig&1)))++sig;
    if(sig>=2*HIDDEN){sig>>=1;++e;}
    if(e>1023)return sign|INF;
    if(sig<HIDDEN)return sign|sig;
    return sign|((uint64_t)(e+1023)<<52)|(sig&FRAC);
}
uint64_t native_adddf3(uint64_t x,uint64_t y){
    if((x&~SIGN)>INF)return x|UINT64_C(0x8000000000000);
    if((y&~SIGN)>INF)return y|UINT64_C(0x8000000000000);
    if((x&~SIGN)==INF||(y&~SIGN)==INF){
        if((x&~SIGN)==INF&&(y&~SIGN)==INF&&((x^y)&SIGN))return INF|UINT64_C(0x8000000000000);
        return (x&~SIGN)==INF?x:y;
    }
    uint64_t sx=x&SIGN,sy=y&SIGN;finite_parts a=unpack(x),b=unpack(y);
    if(!a.sig && !b.sig)return sx&sy;
    if(!a.sig)return y;if(!b.sig)return x;
    if(a.exponent<b.exponent||(a.exponent==b.exponent&&a.sig<b.sig)){
        finite_parts t=a;a=b;b=t;sx=sy;
        /* compare signs from original words, not reordered flags */
    }
    uint64_t p=a.sig<<3,q=shift_sticky(b.sig<<3,(unsigned)(a.exponent-b.exponent));
    int e=a.exponent;uint64_t sum;
    if(((x^y)&SIGN)==0){sum=p+q;if(sum&(HIDDEN<<4)){sum=shift_sticky(sum,1);++e;}}
    else{sum=p-q;if(!sum)return 0;while(sum<(HIDDEN<<3)){sum<<=1;--e;}}
    return pack(sx,sum,e);
}
uint64_t native_muldf3(uint64_t x,uint64_t y){
    uint64_t sign=(x^y)&SIGN;
    if((x&~SIGN)>INF)return x|UINT64_C(0x8000000000000);
    if((y&~SIGN)>INF)return y|UINT64_C(0x8000000000000);
    if((x&~SIGN)==INF||(y&~SIGN)==INF){
        if(!(x&~SIGN)||!(y&~SIGN))return INF|UINT64_C(0x8000000000000);
        return sign|INF;
    }
    finite_parts a=unpack(x),b=unpack(y);
    if(!a.sig||!b.sig)return sign;
    /* 106-bit product held as two limbs using exact 32-bit subproducts. */
    uint64_t ll=(uint64_t)(uint32_t)a.sig*(uint32_t)b.sig;
    uint64_t lh=(uint64_t)(uint32_t)a.sig*(uint32_t)(b.sig>>32);
    uint64_t hl=(uint64_t)(uint32_t)(a.sig>>32)*(uint32_t)b.sig;
    uint64_t hh=(uint64_t)(uint32_t)(a.sig>>32)*(uint32_t)(b.sig>>32);
    uint64_t middle=(ll>>32)+(uint32_t)lh+(uint32_t)hl;
    uint64_t lo=(ll&UINT32_MAX)|(middle<<32);
    uint64_t hi=hh+(lh>>32)+(hl>>32)+(middle>>32);
    unsigned shift=49;int e=a.exponent+b.exponent;
    if(hi&(UINT64_C(1)<<41)){++shift;++e;}
    uint64_t sig=(hi<<(64-shift))|(lo>>shift)|((lo<<(64-shift))!=0);
    return pack(sign,sig,e);
}
