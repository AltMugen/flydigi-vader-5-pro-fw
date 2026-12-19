#ifndef F5_HOST_H
#define F5_HOST_H
#include "protocol.h"

/* USB or radio path selection and the output reports of the USB host. */
typedef enum {
    PATH_UNSET, PATH_DIRECT_USB, PATH_USB_IRQ, PATH_GPIO, PATH_STARTUP
} DesktopPath;
STATIC_ASSERT(desktop_path_size, sizeof(DesktopPath) == 1);

extern DesktopPath desktop_active;

void select_direct(void);
void update_path(void);
void desktop_timer(void);
void track_output(const u8 *p, u32 len);
void expire_output(void);
int output_active(void);
void remember_output(const Report *p, u8 n);
void repeat_output(void);
void configure_uart(void);

#endif
