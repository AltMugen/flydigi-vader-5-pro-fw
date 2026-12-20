#ifndef MAIN_USB_FEATURES_H
#define MAIN_USB_FEATURES_H

#include <stdint.h>

typedef uint8_t (*HidFeature)(uint8_t *data);
extern HidFeature hid_features[8];

#endif
