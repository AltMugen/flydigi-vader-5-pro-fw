/* Device and USB settings. */
#include "app.h"

AppConfig app_config;
u8 hid_info[4];

DeviceInfo device_info = {.signature = 0x01020304};
LinkConfig link_options = {.options = {[0] = 8, [4] = 14, [8] = 13}};
