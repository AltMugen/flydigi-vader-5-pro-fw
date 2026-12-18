#include "modes.h"
#include "log.h"
#include "system/settings.h"
#include "system/status.h"

extern const char trace_dry_run[];

uint16_t output_version;
uint8_t last_flags;
static uint8_t dry;
uint8_t last_mode, last_factory;
uint8_t mode_valid, factory_valid;
uint8_t output_divider;

void update_link_flags(uint8_t flags)
{
    LinkState link = *link_state();
    link.flags = flags != 0;
    update_record(0x80, &link, sizeof link, 0);
    status_flags(link.flags);
}

void set_dry_run(uint8_t enabled)
{
    dry = enabled != 0;
    mode_valid = 0;
    factory_valid = 0;
    trace_log(trace_dry_run, dry);
}

uint8_t dry_run(void)
{
    return dry;
}
