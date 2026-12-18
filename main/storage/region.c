#include <easyflash.h>

/* The F5 starts with the backup slot and resets this pointer after ENV init. */
uint32_t backup_start = 0x08090000;

EfErrCode ef_iap_init(void)
{
    backup_start = EF_START_ADDR + ENV_AREA_SIZE;
    return EF_NO_ERR;
}
