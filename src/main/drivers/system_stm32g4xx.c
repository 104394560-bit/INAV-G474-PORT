/*
 * 本文件属于 INAV / Cleanflight 项目。
 *
 * G4 PORT：system_stm32g4xx.c（对应 INAV 的 drivers/system_stm32f7xx.c）
 *
 * 与 F7 版的差异：
 *   * F7 的 enableGPIOPowerUsageAndNoiseReductions() 打开了 BKPSRAM / DTCM /
 *     OTG_HS / SDMMC / UART7/8 等 G4 上根本不存在的外设，必须换成 G4 的集合；
 *   * G4 没有 ART 加速器/DCache，cycleCounterInit 走 DWT 即可（INAV 通用实现）；
 *   * 系统存储器 Bootloader 地址 G474 = 0x1FFF0000（AN2606）。
 */

#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "platform.h"

#include "drivers/exti.h"
#include "drivers/nvic.h"
#include "drivers/system.h"

void enableGPIOPowerUsageAndNoiseReductions(void)
{
    // G4: 打开 GPIO 端口时钟并把未用引脚置为模拟输入，降低待机噪声
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();

    // 常用总线时钟（DMA / DMAMUX 由各自的驱动按需打开）
    __HAL_RCC_DMA1_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
}

bool isMPUSoftReset(void)
{
    if (RCC->CSR & RCC_CSR_SFTRSTF) {
        return true;
    }
    return false;
}

uint32_t systemBootloaderAddress(void)
{
    // STM32G474 system memory bootloader (AN2606)
    return 0x1FFF0000;
}

void systemInit(void)
{
    checkForBootLoaderRequest();

    // 时钟树在 SystemInit()（target/system_stm32g4xx.c）里已配好

    // NVIC 优先级分组
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITY_GROUPING);

    // 缓存 RCC->CSR，供 isMPUSoftReset() 等使用
    cachedRccCsrValue = RCC->CSR;

    enableGPIOPowerUsageAndNoiseReductions();

    /* G4 的 USB Type-C 死电池下拉（PWR_CR3.UCPD_DBDIS）在上电后默认有效。
     * BF 4.5.1 对同一块板在 systemInit() 中把它关掉；只关 dead battery，
     * 不动 UCPD_STDBY，否则会影响按住 BOOT 进入 ROM bootloader。 */
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    (void)RCC->APB1ENR1;
    PWR->CR3 |= PWR_CR3_UCPD_DBDIS;

    // 1MHz 周期计数器（DWT）
    cycleCounterInit();

    // SysTick 1kHz
    HAL_SYSTICK_Config(HAL_RCC_GetHCLKFreq() / 1000);
    HAL_SYSTICK_CLKSourceConfig(SYSTICK_CLKSOURCE_HCLK);
}
