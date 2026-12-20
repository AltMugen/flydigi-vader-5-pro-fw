#include "driver/adc.h"
#include <stm32f10x_adc.h>
#include <stm32f10x_dma.h>
#include <stm32f10x_gpio.h>
#include <stm32f10x_rcc.h>

static uint16_t samples[ADC_SCANS * ADC_SLOTS];

static inline void calibrate(ADC_TypeDef *adc)
{
    ADC_Cmd(adc, ENABLE);
    ADC_ResetCalibration(adc);
    while (ADC_GetResetCalibrationStatus(adc))
        ;
    ADC_StartCalibration(adc);
    while (ADC_GetCalibrationStatus(adc))
        ;
    ADC_ClearFlag(adc, ADC_FLAG_EOC);
}

void adc_configure(void)
{
    GPIO_InitTypeDef pin;
    ADC_InitTypeDef config;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_ADC1,
                           ENABLE);
    pin.GPIO_Pin = GPIO_Pin_2 | GPIO_Pin_3 | GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6 | GPIO_Pin_7;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &pin);
    pin.GPIO_Pin = GPIO_Pin_1;
    GPIO_Init(GPIOB, &pin);

    RCC_ADCCLKConfig(1u << 29);
    ADC_DeInit(ADC1);
    config.ADC_Mode = ADC_Mode_Independent;
    config.ADC_ScanConvMode = ENABLE;
    config.ADC_ContinuousConvMode = ENABLE;
    config.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    config.ADC_DataAlign = ADC_DataAlign_Right;
    config.ADC_NbrOfChannel = ADC_SLOTS;
    ADC_Init(ADC1, &config);

    /* PA4 occupies three slots. The board takes only the first of them. */
    ADC_RegularChannelConfig(ADC1, ADC_Channel_4, 1, ADC_SampleTime_1Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_2, 2, ADC_SampleTime_1Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_7, 3, ADC_SampleTime_1Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_6, 4, ADC_SampleTime_1Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_4, 5, ADC_SampleTime_1Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_3, 6, ADC_SampleTime_1Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_4, 7, ADC_SampleTime_1Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_9, 8, ADC_SampleTime_1Cycles5);
    calibrate(ADC1);

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC2, ENABLE);
    ADC_DeInit(ADC2);
    config.ADC_Mode = ADC_Mode_Independent;
    config.ADC_ScanConvMode = DISABLE;
    config.ADC_ContinuousConvMode = DISABLE;
    config.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    config.ADC_DataAlign = ADC_DataAlign_Right;
    config.ADC_NbrOfChannel = 1;
    ADC_Init(ADC2, &config);
    ADC_RegularChannelConfig(ADC2, ADC_Channel_5, 1, ADC_SampleTime_239Cycles5);
    calibrate(ADC2);
}

/* The DMA channel writes through buffer. */
// NOLINTNEXTLINE(readability-non-const-parameter)
static inline void configure_dma(uint16_t *buffer, uint32_t count)
{
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);
    DMA_DeInit(DMA1_Channel1);
    DMA_InitTypeDef dma;
    dma.DMA_PeripheralBaseAddr = (uint32_t)&ADC1->DR;
    dma.DMA_MemoryBaseAddr = (uint32_t)buffer;
    dma.DMA_DIR = DMA_DIR_PeripheralSRC;
    dma.DMA_BufferSize = count;
    dma.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    dma.DMA_MemoryInc = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
    dma.DMA_MemoryDataSize = DMA_MemoryDataSize_HalfWord;
    dma.DMA_Mode = DMA_Mode_Circular;
    dma.DMA_Priority = DMA_Priority_High;
    dma.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel1, &dma);
}

void adc_dma_start(uint16_t *buffer, uint32_t count)
{
    configure_dma(buffer, count);
    DMA_Cmd(DMA1_Channel1, ENABLE);
    ADC_DMACmd(ADC1, ENABLE);
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);
}

uint16_t adc_read_battery(void)
{
    ADC_SoftwareStartConvCmd(ADC2, ENABLE);
    while (!ADC_GetFlagStatus(ADC2, ADC_FLAG_EOC))
        ;
    ADC_ClearFlag(ADC2, ADC_FLAG_EOC);
    return ADC_GetConversionValue(ADC2);
}

void adc_start(void)
{
    adc_dma_start(samples, ADC_SCANS * ADC_SLOTS);
}

void adc_sums(uint16_t sums[ADC_SLOTS])
{
    for (uint8_t slot = 0; slot < ADC_SLOTS; ++slot) {
        uint32_t sum = 0;
        for (unsigned scan = 0; scan < ADC_SCANS; ++scan)
            sum += samples[scan * ADC_SLOTS + slot];
        sums[slot] = sum;
    }
}
