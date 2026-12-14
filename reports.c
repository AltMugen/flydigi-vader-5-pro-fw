/* Select the EE or EF report for the next radio packet. */
#include <string.h>
#include "compiler.h"
#include "app.h"

typedef char check_size[sizeof(Packet) == 40 ? 1 : -1];

_attribute_ram_code_sec_ void ee_copy(void)
{
    memcpy(TX_BODY, ee_cache, REPORT_SIZE);
    TX_BODY[4] = ee_flags | 1;
}

_attribute_ram_code_sec_ void select_report(void)
{
    if (!sending_ef) {
        if (!ready) {
            u8 send_ef = has_ef() && !last_ef;
            if (send_ef) {
                memcpy(TX_BODY, ef_cache, REPORT_SIZE);
                clear_ef();
                sending_ef = 1;
            } else {
                ee_copy();
                ee_pending = 0;
            }
            ready = 1;
        } else if (ee_pending) {
            ee_copy();
            ee_pending = 0;
        }
    } else {
        if (has_ef()) {
            memcpy(TX_BODY, ef_cache, REPORT_SIZE);
            clear_ef();
        }
    }
}
