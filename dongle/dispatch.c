/* Build the report handlers as one translation unit. TC32 can then address
 * pending[] from its base and copy input_buffer in words. Keep the flash
 * functions in factory order. route_input runs from RAM. */
#include "scheduler.c"
#include "rumble.c"
#include "input.c"
#include "output.c"
#include "route.c"
