#ifndef MAIN_USB_IMAGE_H
#define MAIN_USB_IMAGE_H

#include <stdbool.h>
#include <stdint.h>

bool image_contains(uint8_t slot, uint32_t offset, uint32_t size);
int image_erase(uint8_t slot, uint32_t offset, uint32_t size);
int image_write(uint8_t slot, uint32_t offset, const uint8_t *source, uint32_t size);
int image_metadata(uint8_t slot, const uint8_t *source, uint32_t size);

#endif
