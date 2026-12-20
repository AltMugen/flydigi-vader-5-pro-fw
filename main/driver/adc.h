#ifndef MAIN_ADC_H
#define MAIN_ADC_H

#include <stdint.h>

enum { ADC_SLOTS = 8, ADC_SCANS = 8 };
void adc_configure(void);
void adc_dma_start(uint16_t *buffer, uint32_t count);
uint16_t adc_read_battery(void);
void adc_start(void);
void adc_sums(uint16_t sums[ADC_SLOTS]);

#endif
