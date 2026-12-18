#include <easyflash.h>

/* The release passes a non-null pointer with zero entries to ef_env_init. */
const ef_env default_settings[1] = {0};
const size_t default_setting_count = 0;
