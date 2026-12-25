/* Generic finite word-buffer math; no protocol or real allocation. */
#include <stdint.h>
extern void *memset(void *,int,unsigned);
typedef struct record {struct record *next;int16_t used;uint16_t capacity;uint32_t refs;uint32_t *words;} record;
typedef struct {uint32_t padding;record *free;record *initial;uint8_t reserved[32];uint32_t active,available;uint8_t reserved2[8];uint8_t *next;uint32_t consumed;} arena;
void native_integer_extend(record *p,int n){int old=p->used;if(old<n){memset(p->words+old,0,(n-old)*4u);}p->used=(int16_t)n;}
record *native_integer_take(arena *a,int n){record *p=a->free;if(p){a->free=p->next;--a->available;native_integer_extend(p,n);}else{p=(record *)a->next;p->words=(uint32_t *)(a->next+16);a->next+=72;p->capacity=14;a->consumed+=72;}p->used=(int16_t)n;p->refs=1;p->next=0;++a->active;return p;}
record *native_integer_arena_init(arena *a,uint8_t *buffer){memset(a,0,68);a->next=buffer;record *p=native_integer_take(a,2);a->initial=p;p->words[0]=0;p->words[1]=1;p->refs=2147440042u;return p;}
record *native_integer_trim(record *p){while(p->used>=2&&!p->words[p->used-1])--p->used;return p;}
record *native_integer_read16(arena *a,const uint8_t *data){record *p=native_integer_take(a,4);for(unsigned i=0;i<4;++i){uint32_t v=0;for(unsigned j=0;j<4;++j)v=(v<<8)|data[4*i+j];p->words[3-i]=v;}return native_integer_trim(p);}
int native_integer_degree(int n,const uint32_t *p){n=(int16_t)n;uint32_t x=p[n-1];if(!x)return -1;int bit=31;while(!(x&(UINT32_C(1)<<bit)))--bit;return (n-1)*32+bit;}
void native_integer_left(record *p,int shift){
 if(shift<1)return;unsigned whole=((unsigned)shift-1)/32,bit=(unsigned)shift-whole*32;int used=p->used;
 if(p->words[used-1]>>(32-bit))native_integer_extend(p,used+1);
 used=p->used;uint32_t carry=0;for(int i=0;i<used;++i){uint32_t x=p->words[i];p->words[i]=carry|(bit==32?0:x<<bit);carry=x>>(32-bit);}
 if(whole){native_integer_extend(p,used+(int)whole);for(int i=used-1;i>=0;--i)p->words[i+whole]=p->words[i];memset(p->words,0,4u*whole);}
}
record *native_integer_xor(record *a,record *b){int n=a->used>b->used?a->used:b->used;native_integer_extend(a->used>b->used?b:a,n);for(int i=n-1;i>=0;--i)a->words[i]^=b->words[i];return a;}
void native_integer_release(arena *a,record *p){if(!p||!p->words||p->refs==2147440042u)return;uint32_t old=p->refs;--p->refs;if((int32_t)old>1)return;p->next=a->free;a->free=p;++a->available;--a->active;}
extern record *native_record_right_shift(record *,int);
/* Generic binary-polynomial remainder over finite public integer fixtures. */
record *native_integer_remainder(arena *arena_,record *a,record *b){
 int minimum=native_integer_degree(b->used,b->words);
 while(native_integer_degree(a->used,a->words)>=minimum){
  native_integer_trim(a);native_integer_trim(b);
  int shift=native_integer_degree(a->used,a->words)-native_integer_degree(b->used,b->words);
  if(shift>0)native_integer_left(b,shift);else native_record_right_shift(b,-shift);
  native_integer_xor(a,b);native_integer_trim(a);
 }
 native_integer_release(arena_,b);return a;
}
