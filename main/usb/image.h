#ifndef MAIN_USB_IMAGE_H
#define MAIN_USB_IMAGE_H

#include "usb/regions.h"
#include <stdbool.h>
#include <stdint.h>

bool image_contains(ImageSlot slot, uint32_t offset, uint32_t size);
int image_erase(ImageSlot slot, uint32_t offset, uint32_t size);
int image_write(ImageSlot slot, uint32_t offset, const uint8_t *source, uint32_t size);
int image_metadata(ImageSlot slot, const uint8_t *source, uint32_t size);

#endif
