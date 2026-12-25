#include "si/bt_hid_snapshot.h"
#include <string.h>
static void subcommand(void*ctx,const uint8_t*f,size_t n)
{
    uint8_t*trace=ctx;trace[0]=1;memcpy(trace+1,f,n);
}
static void send(void*ctx,const uint8_t*f,size_t n)
{uint8_t*t=ctx;t[0]=2;memcpy(t+1,f,n);}
__attribute__((visibility("default"))) unsigned si_diff_bt_output(uint8_t*p,uint8_t*c,uint8_t*h,uint8_t*f,unsigned n,uint8_t*trace)
{return si_bt_hid_output_snapshot(p,c,h,f,n,(SiBtOutputHooks){trace,subcommand,send});}
static void bound_send(void*ctx,const uint8_t*f,size_t n)
{uint8_t*t=ctx;size_t i=t[0];t[1+i]=9;t[2+i]=(uint8_t)n;memcpy(t+3+i,f,n);t[0]=(uint8_t)(i+n+2);}
static void bound_disconnect(void*ctx)
{uint8_t*t=ctx;size_t i=t[0];t[1+i]=10;t[0]=(uint8_t)(i+1);}
__attribute__((visibility("default"))) unsigned si_diff_bt_output_bound(uint8_t*p,uint8_t*c,uint8_t*h,uint8_t*f,unsigned n,uint8_t*t)
{return si_bt_hid_output_bound(p,c,h,f,n,(SiSwitchControlHooks){t,bound_send,bound_disconnect});}
