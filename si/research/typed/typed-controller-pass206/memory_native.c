/* Typed C implementations of the memory and string ABI.
 * Buffers must be valid; word overread by original optimized routines
 * is not reproduced by byte-at-a-time C. No transport/peripheral access. */
#include <stdint.h>
#include <stddef.h>
int32_t native_abs32(int32_t x){return x<0?(int32_t)(0u-(uint32_t)x):x;}
int native_memcmp(const unsigned char *a,const unsigned char *b,size_t n){
    for(size_t i=0;i<n;++i)if(a[i]!=b[i])return (int)a[i]-(int)b[i];
    return 0;
}
void *native_memmove(unsigned char *dst,const unsigned char *src,size_t n){
    uintptr_t d=(uintptr_t)dst,s=(uintptr_t)src;
    if(d>s&&d-s<n){for(size_t i=n;i>0;--i)dst[i-1]=src[i-1];}
    else for(size_t i=0;i<n;++i)dst[i]=src[i];
    return dst;
}
int native_strcmp(const unsigned char *a,const unsigned char *b){
    while(*a&&*a==*b){++a;++b;}
    return (int)*a-(int)*b;
}
unsigned char *native_strcpy(unsigned char *dst,const unsigned char *src){
    unsigned char *p=dst;
    while((*p++=*src++)!=0){}
    return dst;
}
const unsigned char *native_strchr(const unsigned char *src,int c){
    unsigned char x=(unsigned char)c;
    for(;;++src){if(*src==x)return src;if(!*src)return 0;}
}
