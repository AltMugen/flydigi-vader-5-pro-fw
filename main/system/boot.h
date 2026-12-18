#ifndef MAIN_BOOT_H
#define MAIN_BOOT_H

void board_init(void);
void devices_init(void);
void services_init(void);
void boot_step(void);
void wait_for_startup(void);

#endif
