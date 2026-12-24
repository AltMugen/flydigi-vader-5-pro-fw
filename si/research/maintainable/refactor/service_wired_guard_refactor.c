/* Complete return path for the normal wired mode10 service only.
 * Other controller modes and concurrent profile gestures are outside scope.
 * USB transport remains an observed external boundary. */
#include <stdint.h>
extern uint8_t stock_game[];
extern void service_normal_front_native(void);
extern void usb_dispatch_xinput_native(void);
extern void xinput_report_native(void);
extern unsigned xinput_submit_native(const uint8_t *,unsigned);
void service_wired_native(void) {
    if (stock_game[92]!=10) return;
    service_normal_front_native();
    usb_dispatch_xinput_native();
    xinput_report_native();
    if (!(*(uint32_t *)(stock_game+328)&128u)) return;
    (void)xinput_submit_native(stock_game+1692,20);
}
