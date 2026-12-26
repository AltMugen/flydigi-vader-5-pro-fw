/* Main processor startup. The scheduler runs cooperatively after boot. */
#include "control/boot.h"
#include "control/scheduler.h"
#include "system/status.h"

#ifdef F5_DYNAMIC_LIGHTING
#include "system/dynamic_lighting.h"
#endif

int main(void)
{
#ifdef F5_DYNAMIC_LIGHTING
    dynamic_lighting_init();
#endif
    board_init();
#ifdef F5_DYNAMIC_LIGHTING
    /* Restore a saved dynamic config and its active marker if present. Without
     * them the standard lighting records stay active. */
    (void)dynamic_lighting_load();
#endif
    devices_init();
    status_refresh();
    services_init();
    wait_for_startup();
    scheduler_run();
    return 0;
}
