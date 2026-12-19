#ifndef MAIN_STORAGE_PORT_H
#define MAIN_STORAGE_PORT_H

#include <easyflash.h>

extern const ef_env default_settings[];
extern const size_t default_setting_count;

/* EasyFlash declares these board hooks locally in easyflash_init(). */
EfErrCode ef_iap_init(void);
EfErrCode ef_port_init(const ef_env **defaults, size_t *count);

#endif
