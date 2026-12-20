#ifndef MAIN_MAPPING_ZONES_H
#define MAIN_MAPPING_ZONES_H

#include "layer.h"

typedef struct {
    int16_t start, end;
    uint8_t wraps;
} AngleRange;

extern const AngleRange direction_ranges[3][8];

uint16_t zone_threshold(uint16_t value, uint16_t previous, uint16_t margin, uint16_t maximum);
uint8_t axis_ratio(int32_t x, int32_t y);
_Bool in_sector(int16_t x, int16_t y, uint8_t mode, uint8_t sector);
void update_trigger_zones(const TriggerZone *zones, uint8_t count, uint16_t value,
                          uint16_t *previous, MappingRuntime *rt, uint8_t *active);
void update_stick_zones(const StickZones *zones, int16_t x, int16_t y, uint16_t *previous,
                        MappingRuntime *rt, uint16_t *active);
void update_zones(const MappingConfig *config, MappingRuntime *rt, const MappingInput *input,
                  MappingResult *out, uint32_t elapsed);

#endif
