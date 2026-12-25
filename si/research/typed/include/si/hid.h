#ifndef SI_HID_H
#define SI_HID_H
#include "si/input.h"
#include <stdbool.h>
#include <stdint.h>
enum { SI_BT_HEADER = 10, SI_SWITCH_STD = 49, SI_SWITCH_EXT = 362,
       SI_SWITCH_SUPPLEMENT = 312, SI_SWITCH_USB = 64 };
typedef struct {
    uint8_t handle_low, channel[2];
    uint8_t timer, battery_status, status[9];
    bool imu_enabled, status_flag, extra_flag;
} SiSwitchHid;
uint8_t si_crc8(const uint8_t *data, size_t length);
void si_bt_hid_header(uint8_t out[SI_BT_HEADER], uint16_t payload_length,
                      uint8_t handle_low, const uint8_t channel[2]);
void si_switch_fill_status(uint8_t *bt_packet, const uint8_t status[9],
                           bool status_flag, bool extra_flag);
void si_switch_report30(uint8_t out[SI_BT_HEADER+SI_SWITCH_STD],
                        const SiSwitchHid *s, const SiImuHistory *history);
void si_switch_report31(uint8_t out[SI_BT_HEADER+SI_SWITCH_EXT],
                        const SiSwitchHid *s, const SiImuHistory *history,
                        const uint8_t supplement[SI_SWITCH_SUPPLEMENT]);
void si_switch_usb_status81(uint8_t out[SI_SWITCH_USB], const uint8_t identity[6]);
#endif
