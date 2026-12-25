/* Six-word unsigned arithmetic and P-192 prime reduction.
 * Standalone RAM-only math, not a pairing or cryptographic protocol implementation. */
#include <stdint.h>
extern const uint32_t field_prime[6];
unsigned native_field_zero(const uint32_t a[6]){for(unsigned i=0;i<6;i++)if(a[i])return 0;return 1;}
void native_field_copy(uint32_t d[6],const uint32_t a[6]){for(unsigned i=0;i<6;i++)d[i]=a[i];}
void native_field_clear(uint32_t d[6]){for(unsigned i=0;i<6;i++)d[i]=0;}
int native_field_compare(const uint32_t a[6],const uint32_t b[6]){for(int i=5;i>=0;i--){if(a[i]>b[i])return 1;if(a[i]<b[i])return -1;}return 0;}
unsigned native_field_add(uint32_t d[6],const uint32_t a[6],const uint32_t b[6]){unsigned carry=0;for(unsigned i=0;i<6;i++){uint32_t x=a[i],v=x+b[i]+carry;d[i]=v;if(v!=x)carry=v<x;}return carry;}
unsigned native_field_sub(uint32_t d[6],const uint32_t a[6],const uint32_t b[6]){unsigned borrow=0;for(unsigned i=0;i<6;i++){uint32_t x=a[i],v=x-b[i]-borrow;d[i]=v;if(v!=x)borrow=v>x;}return borrow;}
void native_field_half(uint32_t d[6]){uint32_t carry=0;for(int i=5;i>=0;i--){uint32_t x=d[i];d[i]=(x>>1)|carry;carry=x<<31;}}
void native_field_addmod(uint32_t d[6],const uint32_t a[6],const uint32_t b[6]){if(native_field_add(d,a,b)||native_field_compare(d,field_prime)>=0)native_field_sub(d,d,field_prime);}
void native_field_submod(uint32_t d[6],const uint32_t a[6],const uint32_t b[6]){if(native_field_sub(d,a,b))native_field_add(d,d,field_prime);}
void native_field_mac(uint32_t a,uint32_t b,uint32_t *low,uint32_t *high,uint32_t *top){uint64_t x=(uint64_t)a*b,y=((uint64_t)*high<<32)|*low;uint64_t z=x+y;*top+=z<y;*low=(uint32_t)z;*high=(uint32_t)(z>>32);}
void native_field_mulmod(uint32_t d[6],const uint32_t a[6],const uint32_t b[6]){
    uint32_t product[12]={0};
    uint32_t low=0,high=0,top=0;
    for(unsigned n=0;n<11;n++){
        unsigned first=n<6?0:n-5,last=n<6?n:5;
        for(unsigned i=first;i<=last;i++)native_field_mac(a[i],b[n-i],&low,&high,&top);
        product[n]=low;low=high;high=top;top=0;
    }
    product[11]=low;
    /* p=2^192-2^64-1; replace each B^6 with B^2+1, B=2^32. */
    uint64_t s[12];for(unsigned i=0;i<12;i++)s[i]=product[i];
    for(int i=11;i>=6;i--){uint64_t v=s[i];s[i]=0;s[i-6]+=v;s[i-4]+=v;}
    for(;;){for(unsigned i=0;i<6;i++){uint64_t v=s[i]>>32;s[i]&=0xffffffffu;s[i+1]+=v;}if(!s[6])break;uint64_t v=s[6];s[6]=0;s[0]+=v;s[2]+=v;}
    for(unsigned i=0;i<6;i++)d[i]=(uint32_t)s[i];if(native_field_compare(d,field_prime)>=0)native_field_sub(d,d,field_prime);
}
/* Coordinate arithmetic only; caller invariants (separate writable
 * coordinates and canonical field elements) remain explicit. */
void native_field_scale_coordinates(uint32_t x[6],uint32_t y[6],const uint32_t z[6]){
    uint32_t square[6];native_field_mulmod(square,z,z);native_field_mulmod(x,x,square);native_field_mulmod(square,square,z);native_field_mulmod(y,y,square);
}
void native_field_coordinate_pair(uint32_t x1[6],uint32_t y1[6],uint32_t x2[6],uint32_t y2[6]){
    uint32_t sq[6],sum[6],next[6];
    native_field_submod(sq,x2,x1);native_field_mulmod(sq,sq,sq);native_field_mulmod(x1,x1,sq);native_field_mulmod(x2,x2,sq);
    native_field_addmod(sq,y2,y1);native_field_submod(y2,y2,y1);native_field_submod(sum,x2,x1);native_field_mulmod(y1,y1,sum);
    native_field_addmod(sum,x1,x2);native_field_mulmod(x2,y2,y2);native_field_submod(x2,x2,sum);
    native_field_submod(next,x1,x2);native_field_mulmod(y2,y2,next);native_field_submod(y2,y2,y1);
    native_field_mulmod(next,sq,sq);native_field_submod(next,next,sum);native_field_submod(sum,next,x1);native_field_mulmod(sum,sum,sq);native_field_submod(y1,sum,y1);native_field_copy(x1,next);
}
void native_field_coordinate_add(uint32_t x1[6],uint32_t y1[6],uint32_t x2[6],uint32_t y2[6]){
    uint32_t tmp[6];native_field_submod(tmp,x2,x1);native_field_mulmod(tmp,tmp,tmp);native_field_mulmod(x1,x1,tmp);native_field_mulmod(x2,x2,tmp);
    native_field_submod(y2,y2,y1);native_field_mulmod(tmp,y2,y2);native_field_submod(tmp,tmp,x1);native_field_submod(tmp,tmp,x2);native_field_submod(x2,x2,x1);native_field_mulmod(y1,y1,x2);native_field_submod(x2,x1,tmp);native_field_mulmod(y2,y2,x2);native_field_submod(y2,y2,y1);native_field_copy(x2,tmp);
}
/* Standalone bounded coordinate computation, not a pairing implementation.
 * Value semantics: canonical nonnegative six-limb field elements, explicit
 * optional nonzero projective scale and 192 low scalar bits. */
static void modular_half(uint32_t *a){
    unsigned carry=0;if(a[0]&1)carry=native_field_add(a,a,field_prime);native_field_half(a);if(carry)a[5]|=0x80000000u;
}
static void modular_inverse(uint32_t *d){
    if(native_field_zero(d)){native_field_clear(d);return;}
    uint32_t u[6],v[6],x[6],y[6];native_field_copy(u,d);native_field_copy(v,field_prime);native_field_clear(x);native_field_clear(y);x[0]=1;
    int cmp;while((cmp=native_field_compare(u,v))!=0){
        if(!(u[0]&1)){native_field_half(u);modular_half(x);}
        else if(!(v[0]&1)){native_field_half(v);modular_half(y);}
        else if(cmp>0){native_field_sub(u,u,v);native_field_half(u);native_field_submod(x,x,y);modular_half(x);}
        else{native_field_sub(v,v,u);native_field_half(v);native_field_submod(y,y,x);modular_half(y);}
    }
    native_field_copy(d,x);
}
void native_field_scalar(uint32_t *out,const uint32_t *point,const uint32_t *scalar,const uint32_t *initial_scale){
    uint32_t x[2][6],y[2][6],z[6],t[6],a[6];
    native_field_copy(x[1],point);native_field_copy(y[1],point+6);
    if(initial_scale)native_field_copy(z,initial_scale);else{native_field_clear(z);z[0]=1;}
    native_field_copy(x[0],x[1]);native_field_copy(y[0],y[1]);native_field_scale_coordinates(x[1],y[1],z);
    if(!native_field_zero(z)){
        native_field_mulmod(t,y[1],y[1]);native_field_mulmod(a,x[1],t);native_field_mulmod(t,t,t);native_field_mulmod(y[1],y[1],z);native_field_mulmod(z,z,z);
        native_field_addmod(x[1],x[1],z);native_field_addmod(z,z,z);native_field_submod(z,x[1],z);native_field_mulmod(x[1],x[1],z);native_field_addmod(z,x[1],x[1]);native_field_addmod(x[1],x[1],z);modular_half(x[1]);
        native_field_mulmod(z,x[1],x[1]);native_field_submod(z,z,a);native_field_submod(z,z,a);native_field_submod(a,a,z);native_field_mulmod(x[1],x[1],a);native_field_submod(t,x[1],t);native_field_copy(x[1],z);native_field_copy(z,y[1]);native_field_copy(y[1],t);
    }
    native_field_scale_coordinates(x[0],y[0],z);
    for(int i=191;i>=1;i--){unsigned b=(scalar[(unsigned)i/32]>>((unsigned)i%32))&1u;native_field_coordinate_pair(x[b],y[b],x[1-b],y[1-b]);native_field_coordinate_add(x[1-b],y[1-b],x[b],y[b]);}
    unsigned b=scalar[0]&1u;native_field_coordinate_pair(x[b],y[b],x[1-b],y[1-b]);native_field_submod(z,x[1],x[0]);native_field_mulmod(z,z,y[b]);native_field_mulmod(z,z,point);modular_inverse(z);native_field_mulmod(z,z,point+6);native_field_mulmod(z,z,x[b]);native_field_coordinate_add(x[1-b],y[1-b],x[b],y[b]);native_field_scale_coordinates(x[0],y[0],z);native_field_copy(out,x[0]);native_field_copy(out+6,y[0]);
}
