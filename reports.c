/* Select the EE or EF report for the next radio packet. */
#include "compiler.h"
#include "app.h"

_attribute_ram_code_sec_ void ee_copy(void)
{
    tx.report = ee_cache;
    tx.report.input.groups = ee_group_mask | GROUP_GAMEPAD;
}

_attribute_ram_code_sec_ void select_report(void)
{
    if (sending_ef) {
        if (has_ef()) {
            tx.report = last_ef_report;
            clear_ef();
        }
        return;
    }
    if (!ready) {
        u8 send_ef = has_ef() && !last_ef;
        if (send_ef) {
            tx.report = last_ef_report;
            clear_ef();
            sending_ef = 1;
        } else {
            ee_copy();
            ee_cache_pending = 0;
        }
        ready = 1;
    } else if (ee_cache_pending) {
        ee_copy();
        ee_cache_pending = 0;
    }
}
