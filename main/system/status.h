#ifndef MAIN_STATUS_H
#define MAIN_STATUS_H

#include <stdint.h>

typedef struct {
    uint8_t mode, transport, link, charging, startup;
    uint8_t battery_low, cable, percent, battery_step, flags, extra;
} LinkState;

typedef struct {
    uint8_t mode, transport, startup, power, link;
    uint8_t charging, battery_low, cable, connected, percent;
    uint8_t battery_level, flags;
} DeviceStatus;

void set_link_mode(uint8_t mode);
void set_transport(uint8_t transport);
void set_link(uint8_t state);
void set_resume_flag(uint8_t startup);
LinkState *link_state(void);
DeviceStatus *device_status(void);

void status_mode(uint8_t mode);
void status_transport(uint8_t transport);
void status_startup(uint8_t stage);
void status_power(uint8_t power);
void status_link(uint8_t link);
void status_charging(uint8_t charging);
void status_battery_low(uint8_t low);
void status_cable(uint8_t cable);
void status_connected(uint8_t connected);
void status_percent(uint8_t percent);
void status_battery_level(uint8_t level);
void status_flags(uint8_t flags);
void status_refresh(void);
void status_init(void);

void set_startup_stage(uint8_t stage);
uint8_t startup_stage(void);
uint8_t power_state(void);

#endif
