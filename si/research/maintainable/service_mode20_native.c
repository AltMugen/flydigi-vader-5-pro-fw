/* Complete-return gate paths only for service mode20.
 * Active profile execution (enabled==1 && skip==0) remains outside scope.
 * The raw Main packet is not the mapped local stick/button output. */
#include <stdint.h>
#include <stddef.h>
extern uint8_t stock_game[];
extern void service_normal_front_native(void);
extern unsigned main_buttons_native(void),companion_battery(void);
extern int32_t companion_gyro_x(void),companion_gyro_y(void);
extern void *stock_memcpy(void *,const void *,unsigned);
typedef struct {
    uint32_t buttons;
    uint8_t axes[4],triggers[2];
    int16_t gyro_x,gyro_y;
    uint16_t battery;
} Mode20Report;
_Static_assert(sizeof(Mode20Report)==16 && offsetof(Mode20Report,gyro_x)==10 &&
               offsetof(Mode20Report,battery)==14,"stock mode20 packet ABI");
void __attribute__((noinline)) service_mode20_report_native(void) {
    Mode20Report report={.buttons=0,.axes={0,0,0,0},.triggers={0,0},.gyro_x=0,.gyro_y=0,.battery=0};
    report.buttons=main_buttons_native();
    stock_memcpy(report.axes,stock_game+945,4);
    stock_memcpy(report.triggers,stock_game+966,2);
    report.gyro_x=(int16_t)companion_gyro_x();
    report.gyro_y=(int16_t)companion_gyro_y();
    report.battery=(uint16_t)companion_battery();
    stock_memcpy(stock_game+708,&report,16);
}
void service_mode20_gated_native(void) {
    if (stock_game[92]!=20) return;
    service_normal_front_native();
    if (!stock_game[99]) return;
    service_mode20_report_native();
    if (stock_game[99]==1 && stock_game[57]) stock_game[57]=0;
}
