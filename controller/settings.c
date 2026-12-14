/* Device and USB settings. */
#include "app.h"

AppConfig app_config;
/* GET_REPORT for feature ID 5 appends these bytes after 04 55 91 01. */
u8 hid_info[4];

DeviceInfo device_info = {.signature = 0x01020304};
u8 radio_link_option = DEFAULT_LINK_OPTION;

LinkFrame pairing_template = {.dma_length = 14, .radio_length = 13};
