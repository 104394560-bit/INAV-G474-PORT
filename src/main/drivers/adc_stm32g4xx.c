/*
 * 本文件属于 INAV / Cleanflight 项目。
 *
 * G4 PORT：STM32G4 的 ADC 驱动（HAL API，ADC1 + DMA1 + DMAMUX）。
 *
 * 与 F7 版的差别（G4 = ADC345 架构）：
 *   * ADC 时钟在 AHB2（RCC_AHB2ENR_ADC12EN），不是 APB2；
 *   * HAL 初始化字段变了：多了 GainCompensation / Overrun / OversamplingMode，
 *     没有 NbrOfDiscConversion / Offset；
 *   * 通道配置结构多了 SingleDiff / OffsetNumber；
 *   * 必须先 HAL_ADCEx_Calibration_Start()，否则 12bit 结果偏差很大；
 *   * DMA 是 channel + DMAMUX：请求源由 DMA_REQUEST_ADCx 指定。
 *
 * 本板只有 ADC1 上接了电池电压 / 电流采样，故只实现 ADC1。
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"
#include "drivers/time.h"

#include "drivers/io.h"
#include "io_impl.h"
#include "rcc.h"
#include "dma.h"

#include "drivers/sensor.h"
#include "drivers/accgyro/accgyro.h"

#include "adc.h"
#include "adc_impl.h"

#ifndef ADC_INSTANCE
#define ADC_INSTANCE        ADC1
#endif

// 采样时间：ADC 时钟 42MHz 时 640.5 周期 ≈ 15us，足够驱动高阻分压
#define ADC_SAMPLE_TIME     ADC_SAMPLETIME_640CYCLES_5

static adcDevice_t adcHardware[ADCDEV_COUNT] = {
    {
        .ADCx          = ADC1,
        .rccADC        = RCC_AHB2(ADC12),
        .rccDMA        = RCC_AHB1(DMA1),
        .DMAy_Channelx = DMA1_Channel1,
        .dmaMuxId      = DMA_REQUEST_ADC1,
        .enabled       = false,
        .usedChannelCount = 0,
    },
};

/*
 * 引脚 -> ADC 通道映射（G4 的 ADC1 通道编号与 F7 完全不同！）
 *   PA0..PA3 -> ADC1_IN1..IN4      PA4/PA5 -> IN17/IN13
 *   PA6/PA7  -> IN3/IN4            PB0/PB1  -> IN15/IN12
 *   PC0..PC3 -> IN6..IN9           PC4/PC5  -> ADC2 的 IN5/IN11（ADC1 不可用）
 * 表长必须 == ADC_TAG_MAP_COUNT（G4 走默认分支，值为 10）。
 */
const adcTagMap_t adcTagMap[ADC_TAG_MAP_COUNT] = {
    { DEFIO_TAG_E__PA0, ADC_CHANNEL_1  },
    { DEFIO_TAG_E__PA1, ADC_CHANNEL_2  },
    { DEFIO_TAG_E__PA2, ADC_CHANNEL_3  },
    { DEFIO_TAG_E__PA3, ADC_CHANNEL_4  },
    { DEFIO_TAG_E__PA4, ADC_CHANNEL_17 },
    { DEFIO_TAG_E__PA5, ADC_CHANNEL_13 },
    { DEFIO_TAG_E__PA6, ADC_CHANNEL_3  },
    { DEFIO_TAG_E__PA7, ADC_CHANNEL_4  },
    { DEFIO_TAG_E__PB0, ADC_CHANNEL_15 },
    { DEFIO_TAG_E__PB1, ADC_CHANNEL_12 },
};

ADCDevice adcDeviceByInstance(ADC_TypeDef *instance)
{
    if (instance == ADC1) {
        return ADCDEV_1;
    }
    return ADCINVALID;
}

static void adcInstanceInit(ADCDevice adcDevice)
{
    adcDevice_t * adc = &adcHardware[adcDevice];

    RCC_ClockCmd(adc->rccDMA, ENABLE);
    RCC_ClockCmd(adc->rccADC, ENABLE);

    adc->ADCHandle.Instance = adc->ADCx;

    // 先 DeInit，把 ADC 公共寄存器（CCR）恢复到已知状态，再校准
    HAL_ADC_DeInit(&adc->ADCHandle);

    adc->ADCHandle.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;   // 168/4 = 42MHz < 60MHz
    adc->ADCHandle.Init.Resolution            = ADC_RESOLUTION_12B;
    adc->ADCHandle.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
    adc->ADCHandle.Init.GainCompensation      = 0;
    adc->ADCHandle.Init.ScanConvMode          = adc->usedChannelCount > 1 ? ADC_SCAN_ENABLE : ADC_SCAN_DISABLE;
    adc->ADCHandle.Init.EOCSelection          = ADC_EOC_SEQ_CONV;
    adc->ADCHandle.Init.LowPowerAutoWait      = DISABLE;
    adc->ADCHandle.Init.ContinuousConvMode    = ENABLE;
    adc->ADCHandle.Init.NbrOfConversion       = adc->usedChannelCount;
    adc->ADCHandle.Init.DiscontinuousConvMode = DISABLE;
    adc->ADCHandle.Init.ExternalTrigConv      = ADC_SOFTWARE_START;
    adc->ADCHandle.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_NONE;
    adc->ADCHandle.Init.DMAContinuousRequests = ENABLE;
    adc->ADCHandle.Init.Overrun               = ADC_OVR_DATA_OVERWRITTEN;
    adc->ADCHandle.Init.OversamplingMode      = DISABLE;

    if (HAL_ADC_Init(&adc->ADCHandle) != HAL_OK) {
        return;
    }

    // G4 必须做一次单端校准，否则读数系统性偏低
    if (HAL_ADCEx_Calibration_Start(&adc->ADCHandle, ADC_SINGLE_ENDED) != HAL_OK) {
        return;
    }

    adc->DmaHandle.Instance                 = adc->DMAy_Channelx;
    adc->DmaHandle.Init.Request             = adc->dmaMuxId;   // DMAMUX 请求源
    adc->DmaHandle.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    adc->DmaHandle.Init.PeriphInc           = DMA_PINC_DISABLE;
    adc->DmaHandle.Init.MemInc              = DMA_MINC_ENABLE;
    adc->DmaHandle.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    adc->DmaHandle.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
    adc->DmaHandle.Init.Mode                = DMA_CIRCULAR;
    adc->DmaHandle.Init.Priority            = DMA_PRIORITY_HIGH;

    if (HAL_DMA_Init(&adc->DmaHandle) != HAL_OK) {
        return;
    }

    __HAL_LINKDMA(&adc->ADCHandle, DMA_Handle, adc->DmaHandle);

    uint32_t rank = 1;
    for (int i = ADC_CHN_1; i < ADC_CHN_COUNT; i++) {
        if (!adcConfig[i].enabled || adcConfig[i].adcDevice != adcDevice) {
            continue;
        }

        ADC_ChannelConfTypeDef sConfig = {0};
        sConfig.Channel      = adcConfig[i].adcChannel;
        sConfig.Rank         = rank++;
        sConfig.SamplingTime = adcConfig[i].sampleTime;
        sConfig.SingleDiff   = ADC_SINGLE_ENDED;
        sConfig.OffsetNumber = ADC_OFFSET_NONE;
        sConfig.Offset       = 0;

        if (HAL_ADC_ConfigChannel(&adc->ADCHandle, &sConfig) != HAL_OK) {
            return;
        }
    }

    if (adc->usedChannelCount > 0) {
        HAL_ADC_Start_DMA(&adc->ADCHandle,
                          (uint32_t *)&adcValues[adcDevice],
                          adc->usedChannelCount * ADC_AVERAGE_N_SAMPLES);
    }
}

void adcHardwareInit(drv_adc_config_t *init)
{
    UNUSED(init);
    int configuredAdcChannels = 0;

    for (int i = ADC_CHN_1; i < ADC_CHN_COUNT; i++) {
        if (!adcConfig[i].tag) {
            continue;
        }

        adcDevice_t * adc = &adcHardware[adcConfig[i].adcDevice];

        IOInit(IOGetByTag(adcConfig[i].tag), OWNER_ADC, RESOURCE_ADC_CH1 + (i - ADC_CHN_1), 0);
        IOConfigGPIO(IOGetByTag(adcConfig[i].tag), IO_CONFIG(GPIO_MODE_ANALOG, 0, GPIO_NOPULL));

        adcConfig[i].adcChannel = adcChannelByTag(adcConfig[i].tag);
        adcConfig[i].dmaIndex   = adc->usedChannelCount++;
        adcConfig[i].sampleTime = ADC_SAMPLE_TIME;
        adcConfig[i].enabled    = true;

        adc->enabled = true;
        configuredAdcChannels++;
    }

    if (configuredAdcChannels == 0) {
        return;
    }

    for (int i = 0; i < ADCDEV_COUNT; i++) {
        if (adcHardware[i].enabled) {
            adcInstanceInit(i);
        }
    }
}
