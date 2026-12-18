#ifndef MAIN_STORAGE_CRC_H
#define MAIN_STORAGE_CRC_H

#include <stdint.h>

static inline uint16_t crc16(const uint8_t *data, uint16_t size)
{
    uint16_t crc = 0xffff;
    for (uint16_t i = 0; i < size; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t j = 0; j < 8; ++j) {
            crc = (crc & 0x8000) ? (uint16_t)(crc << 1) ^ 0x1021 : crc << 1;
        }
    }
    return crc;
}

static inline uint32_t crc32(const uint8_t *data, uint16_t size)
{
    uint32_t crc = UINT32_MAX;
    for (uint16_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit)
            crc = crc & 1 ? (crc >> 1) ^ 0xedb88320 : crc >> 1;
    }
    return ~crc;
}

#endif
