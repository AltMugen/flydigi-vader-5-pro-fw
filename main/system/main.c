/* Main processor startup. The scheduler runs cooperatively after boot. */
#include "system/boot.h"
#include "system/scheduler.h"
#include "system/status.h"

int main(void)
{
    board_init();
    devices_init();
    status_refresh();
    services_init();
    wait_for_startup();
    scheduler_run();
    return 0;
}
