#include "stick.h"
#include <string.h>

void rebound_init(Rebound *rebound)
{
    if (rebound)
        memset(rebound, 0, sizeof *rebound);
}
