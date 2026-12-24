/* Diagnostic native USB OTG/SD event dispatcher. Media, RTOS, clock,
 * endpoint and controller register effects are observed fake boundaries
 * in interpreter tests; never executed on actual equipment. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern const uint8_t stock_sd_names[],stock_sys_name[],stock_msd_name[];
extern volatile uint32_t stock_sie[],stock_usb_port[];
extern void stock_clock_set(const uint8_t*,unsigned),stock_usb_setup(unsigned,unsigned);
extern void stock_mutex_create(void*),stock_mutex_lock(void*,unsigned),stock_mutex_unlock(void*);
extern int stock_task_create(uint32_t,const uint8_t*);
extern uintptr_t stock_media_open(const uint8_t*,unsigned);
extern void stock_media_release(uintptr_t),stock_msc_stop(void);
typedef struct {
    uint8_t prefix[48],media_flag,pad[3];
    uintptr_t media;uint32_t callback;
} MscContext;
typedef struct {uint8_t type,pad[3];uint32_t source;uint8_t action,pad2[3];const uint8_t*detail;} DeviceEvent;
_Static_assert(offsetof(MscContext,media)==52&&offsetof(MscContext,callback)==56,"MSC ABI");
_Static_assert(offsetof(DeviceEvent,detail)==12,"device event ABI");
static MscContext *msc(void){return *(MscContext **)(stock_game+228);}
unsigned __attribute__((noinline)) usb_msc_callback_native(uint32_t callback){
    MscContext*m=msc();if(!m)return 0;m->callback=callback;return 1;
}
void __attribute__((noinline)) usb_media_close_native(void){
    void *mutex=stock_game+2044;stock_mutex_lock(mutex,0);
    MscContext*m=msc();
    if(m&&m->media){stock_media_release(m->media);msc()->media=0;}
    stock_mutex_unlock(mutex);
}
static void media_open(const uint8_t*name){
    MscContext*m=msc();if(!m||m->media)return;
    uintptr_t media=stock_media_open(name,0);
    msc()->media=media;if(media)msc()->media_flag=0;
}
void __attribute__((noinline)) usb_clear_io_native(void){
    stock_sie[0]=0;stock_sie[1]=0;stock_usb_port[0]=0;stock_usb_port[1]=0;
}
void usb_device_event_native(const DeviceEvent*e){
    uint8_t*g=stock_game;
    if(e->type!=4)return;
    if(e->source==0x53443000||e->source==0x53443100){
        if(e->action==0){usb_media_close_native();media_open(stock_sd_names+(e->source==0x53443100?4:0));}
        else if(e->action==1)usb_media_close_native();
        return;
    }
    if(e->source!=0x4f544700||e->detail[0]!='s')return;
    if(e->action==2){
        g[2]=(uint8_t)(e->detail[2]-'0');
        stock_clock_set(stock_sys_name,192000000);
        stock_usb_setup(g[2],8);
        (void)usb_msc_callback_native(0x1e00e36);
        g[232]=1;stock_mutex_create(g+2044);
        (void)stock_task_create(0x1e00fbe,stock_msd_name);
        return;
    }
    stock_sie[0]&=~(1u<<11);
    if(usb_msc_callback_native(0)){usb_media_close_native();stock_msc_stop();}
    stock_usb_setup(g[2],0);
    if(g[232]){g[232]=0;stock_msc_stop();}
    usb_clear_io_native();
}
