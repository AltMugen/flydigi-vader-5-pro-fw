#include <stdint.h>
#include <stddef.h>
/* Native EP0 context, observed prefix only. All operations stage RAM;
 * callbacks stored as pointers but never executed here. */
typedef struct { uint8_t opaque0,stage;uint16_t length;uint8_t *buffer,*cursor;uint32_t opaque12;void (*callback)(void);uint8_t status,more;} Ep0;
_Static_assert(offsetof(Ep0,stage)==1,"stage");_Static_assert(offsetof(Ep0,length)==2,"length");_Static_assert(offsetof(Ep0,buffer)==4,"buffer");_Static_assert(offsetof(Ep0,cursor)==8,"cursor");_Static_assert(offsetof(Ep0,callback)==16,"callback");_Static_assert(offsetof(Ep0,status)==20,"status");_Static_assert(offsetof(Ep0,more)==21,"more");
extern uint8_t stock_game[];
extern const uint8_t stock_descriptor_constants[];
extern uint8_t *usb_ep0_stage_native(volatile uint8_t *,unsigned,const uint8_t *,unsigned);
extern unsigned usb_hid_descriptor_length_native(unsigned);
extern const uint8_t *usb_hid_descriptor_pointer_native(unsigned);
extern volatile uint8_t *usb_report_callback_native(volatile uint8_t *);
extern void *memcpy(void *,const void *,size_t);
static unsigned le16(const uint8_t *p){return (unsigned)p[0]|((unsigned)p[1]<<8);}
static void raw_reply(Ep0 *ctx,const uint8_t *data,unsigned requested,unsigned copied){memcpy(ctx->buffer,data,copied);ctx->cursor=ctx->buffer;ctx->length=requested<=copied?requested:copied;ctx->more=requested>copied;ctx->stage=1;}
static unsigned low_count(unsigned w,unsigned cap,unsigned mask){return (w&mask)>=cap?cap:(uint8_t)w;}
static uint8_t ep0_setup(Ep0 *ctx,const uint8_t p[8],unsigned secondary){unsigned kind=p[0]&0x60u,request=p[1],type=p[3],w=le16(p+6),index=le16(p+4);uint8_t mode=stock_game[92];const uint8_t *table=stock_descriptor_constants;
 if(kind==0){if(request==6){if(type==0x21){uint8_t *out=usb_ep0_stage_native((uint8_t *)ctx,w,table+(mode==10?3881:2396),9);unsigned length=usb_hid_descriptor_length_native(index);out[7]=length;out[8]=length>>8;}else if(type==0x22){unsigned n=usb_hid_descriptor_length_native(index);if(!secondary&&mode==12){if(w==187){stock_game[48]=0;n=0;}else{*(uint32_t *)(stock_game+328)|=0x2000u;stock_game[48]=2;}}const uint8_t *source=usb_hid_descriptor_pointer_native(index);usb_ep0_stage_native((uint8_t *)ctx,w,source,n);}return 0;}
 if(request==0){ctx->stage=3;return 0;}if(request==7){ctx->stage=0;return 0;}if(request==10){if(w){ctx->stage=3;return 0;}if(ctx->status==4){ctx->buffer[0]=0;usb_ep0_stage_native((uint8_t *)ctx,w,ctx->buffer,1);return 0;}if(ctx->status==2||ctx->status==3)ctx->stage=3;return 0;}if(request==11&&(ctx->status==2||ctx->status==3||ctx->status==4))ctx->stage=3;return 0;}
 if(kind==0x40){if(request==144){if(mode==10)raw_reply(ctx,table+2821,w,low_count(w,40,0xf8));else ctx->stage=3;}else if(request==1){if(type==1)raw_reply(ctx,table+1603,w,low_count(w,20,0xfc));else if(type==0)raw_reply(ctx,table,w,low_count(w,8,0xf8));else ctx->stage=3;}else ctx->stage=3;return 0;}
 if(kind==0x20){if(request==1){if(type==3)raw_reply(ctx,table+3496,w,64);else if(type==1)raw_reply(ctx,table+434,w,9);else ctx->stage=0;}else if(request==2){ctx->buffer[0]=0;usb_ep0_stage_native((uint8_t *)ctx,w,ctx->buffer,1);}else if(request==9){ctx->stage=2;usb_report_callback_native((uint8_t *)ctx);}else if(request==10)ctx->stage=0;return 0;}return 0;}
uint8_t ep0_primary_native(Ep0 *ctx,const uint8_t p[8]){return ep0_setup(ctx,p,0);}
uint8_t ep0_secondary_native(Ep0 *ctx,const uint8_t p[8]){return ep0_setup(ctx,p,1);}
