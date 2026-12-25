#include <stdint.h>
extern void *memcpy(void *,const void *,unsigned);
typedef struct record {struct record *next;int16_t used;uint16_t capacity;uint32_t refs;uint32_t *words;} record;
typedef struct {uint32_t padding;record *free;record *initial;uint8_t reserved[32];uint32_t active,available;uint8_t reserved2[8];uint8_t *next;uint32_t consumed;} arena;
extern int native_integer_degree(int,const uint32_t *);
extern void native_integer_left(record *,int);
extern record *native_record_right_shift(record *,int),*native_integer_xor(record *,record *),*native_integer_take(arena *,int);
extern void native_integer_release(arena *,record *);
/* Finite scratch arena, only generic public binary-polynomial arithmetic. */
record *native_integer_product(arena *ar,record *a,record *b){
 int last=native_integer_degree(b->used,b->words),prev=0;record *tmp=0;
 for(int bit=0;bit<=last;++bit){
  if(b->words[0]&1){
   if(tmp){native_integer_left(tmp,bit-prev);native_integer_xor(a,tmp);}
   else{native_integer_left(a,bit);tmp=native_integer_take(ar,a->used);memcpy(tmp->words,a->words,4u*a->used);}
   prev=bit;
  }
  b=native_record_right_shift(b,1);
 }
 native_integer_release(ar,tmp);native_integer_release(ar,b);return a;
}
