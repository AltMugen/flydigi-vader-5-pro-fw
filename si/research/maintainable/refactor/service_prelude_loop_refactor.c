/* Scoped prelude of the periodic controller service. This does not replace
 * the complete 0x1e084b8 task. The first subsequent link-button branch is
 * outside this routine. Existing reports, input state and transport gates
 * are retained; all I/O is external to this diagnostic source. */
#include <stdint.h>
extern uint8_t stock_game[];
extern void *stock_memcpy(void *,const void *,unsigned);
extern void local_axes_tick_native(void);
extern void xinput_report_native(void);
extern void startup_input_native(void);
void service_prelude_native(void) {
    if (stock_game[92]==10 && (*(uint32_t *)(stock_game+328)&128u)) {
        uint8_t snapshot[8];
        unsigned remaining=9;
        do {
            stock_memcpy(snapshot,stock_game+650,8);
            local_axes_tick_native();
            xinput_report_native();
        } while (--remaining);
    }
    startup_input_native();
}
