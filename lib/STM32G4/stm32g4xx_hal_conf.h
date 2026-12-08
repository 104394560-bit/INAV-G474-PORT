/**
  ******************************************************************************
  * @file    stm32g4xx_hal_conf.h
  * @brief   INAV STM32G474 (BETAFPVG473) 移植专用 HAL 配置
  *
  * 背景：Betaflight 的 STM32G4 HAL 库只提供 stm32g4xx_hal_conf_template.h，
  *       没有实际的 stm32g4xx_hal_conf.h。而 stm32g4xx_hal.h 会无条件
  *       #include "stm32g4xx_hal_conf.h"。run#5 里 INAV 的
  *       src/utils/settings.rb 在编译类型探测文件时就是缺这个头文件而中断，
  *       导致 "No types resolved" 并让 ninja 的第一步失败。
  *
  * 本文件由 scripts/build_all.sh 复制到
  *   lib/main/STM32G4/Drivers/STM32G4xx_HAL_Driver/Inc/
  * 只启用 cmake/stm32g4.cmake 的 STM32G4_HAL_SRC 里实际编译的模块，
  * 其余模块一律关闭，以减小编译面与固件体积。
  *
  * 基于 ST STM32G4xx HAL conf template（BSD-3-Clause）裁剪。
  ******************************************************************************
  */

#ifndef STM32G4xx_HAL_CONF_H
#define STM32G4xx_HAL_CONF_H

#ifdef __cplusplus
extern "C" {
#endif

/* ########################## Module Selection ############################## */
#define HAL_MODULE_ENABLED
#define HAL_ADC_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_EXTI_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_I2C_MODULE_ENABLED
#define HAL_PCD_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_RTC_MODULE_ENABLED
#define HAL_SPI_MODULE_ENABLED
#define HAL_TIM_MODULE_ENABLED
#define HAL_UART_MODULE_ENABLED
#define HAL_USART_MODULE_ENABLED
/* 以下模块未编进固件，保持关闭：COMP/CORDIC/CRC/CRYP/DAC/FDCAN/FMAC/
 * HRTIM/IRDA/IWDG/I2S/LPTIM/NAND/NOR/OPAMP/QSPI/RNG/SAI/SMARTCARD/
 * SMBUS/SRAM/WWDG */

/* ########################## Oscillator Values ############################# */
/* HSE_VALUE 由 INAV 的 cmake 以 -DHSE_VALUE=8000000 传入；此处用 !defined
 * 保护，避免与命令行重复定义（本板实际无外部晶振，时钟树走 HSI，见
 * src/main/target/system_stm32g4xx.c，不依赖 HSE_VALUE 的数值）。 */
#if !defined(HSE_VALUE)
#define HSE_VALUE               (8000000UL)
#endif
#if !defined(HSE_STARTUP_TIMEOUT)
#define HSE_STARTUP_TIMEOUT     (100UL)
#endif
#if !defined(HSI_VALUE)
#define HSI_VALUE               (16000000UL)
#endif
#if !defined(HSI48_VALUE)
#define HSI48_VALUE             (48000000UL)   /* USB FS 时钟源 */
#endif
#if !defined(LSI_VALUE)
#define LSI_VALUE               (32000UL)
#endif
#if !defined(LSE_VALUE)
#define LSE_VALUE               (32768UL)
#endif
#if !defined(LSE_STARTUP_TIMEOUT)
#define LSE_STARTUP_TIMEOUT     (5000UL)
#endif
#if !defined(EXTERNAL_CLOCK_VALUE)
#define EXTERNAL_CLOCK_VALUE    (48000UL)
#endif

/* ########################## System Configuration ########################## */
#define VDD_VALUE                   (3300UL)
#define TICK_INT_PRIORITY           (0x0FUL)
#define USE_RTOS                    0U
#define PREFETCH_ENABLE             0U
#define INSTRUCTION_CACHE_ENABLE    1U
#define DATA_CACHE_ENABLE           1U
#define USE_SPI_CRC                 1U
/* USE_FULL_ASSERT 不定义：省代码，参数检查由 INAV 自己负责 */

/* ########################## Register Callbacks ############################ */
/* 全部保持 0（默认），不使用 HAL 的 register-callback 机制 */

/* ############################## Includes ############################### */
#ifdef HAL_RCC_MODULE_ENABLED
#include "stm32g4xx_hal_rcc.h"
#endif
#ifdef HAL_GPIO_MODULE_ENABLED
#include "stm32g4xx_hal_gpio.h"
#endif
#ifdef HAL_DMA_MODULE_ENABLED
#include "stm32g4xx_hal_dma.h"
#endif
#ifdef HAL_CORTEX_MODULE_ENABLED
#include "stm32g4xx_hal_cortex.h"
#endif
#ifdef HAL_ADC_MODULE_ENABLED
#include "stm32g4xx_hal_adc.h"
#endif
#ifdef HAL_EXTI_MODULE_ENABLED
#include "stm32g4xx_hal_exti.h"
#endif
#ifdef HAL_FLASH_MODULE_ENABLED
#include "stm32g4xx_hal_flash.h"
#endif
#ifdef HAL_I2C_MODULE_ENABLED
#include "stm32g4xx_hal_i2c.h"
#endif
#ifdef HAL_PCD_MODULE_ENABLED
#include "stm32g4xx_hal_pcd.h"
#endif
#ifdef HAL_PWR_MODULE_ENABLED
#include "stm32g4xx_hal_pwr.h"
#endif
#ifdef HAL_RTC_MODULE_ENABLED
#include "stm32g4xx_hal_rtc.h"
#endif
#ifdef HAL_SPI_MODULE_ENABLED
#include "stm32g4xx_hal_spi.h"
#endif
#ifdef HAL_TIM_MODULE_ENABLED
#include "stm32g4xx_hal_tim.h"
#endif
#ifdef HAL_UART_MODULE_ENABLED
#include "stm32g4xx_hal_uart.h"
#endif
#ifdef HAL_USART_MODULE_ENABLED
#include "stm32g4xx_hal_usart.h"
#endif

/* ########################## LL 驱动头文件 ############################### */
/* ST 的 G4 HAL 里 stm32g4xx_hal.h 并不 include LL 头（F7/H7 会 include），
 * 而 INAV 的 timer_impl_hal.c / bus_spi_hal_ll.c 直接调用 LL_xxx()。
 * 这里由 HAL conf 统一补上，等价于 F7 上的行为。 */
#ifdef USE_FULL_LL_DRIVER
#include "stm32g4xx_ll_adc.h"
#include "stm32g4xx_ll_bus.h"
#include "stm32g4xx_ll_dma.h"
#include "stm32g4xx_ll_dmamux.h"
#include "stm32g4xx_ll_exti.h"
#include "stm32g4xx_ll_gpio.h"
#include "stm32g4xx_ll_rcc.h"
#include "stm32g4xx_ll_spi.h"
#include "stm32g4xx_ll_tim.h"
#include "stm32g4xx_ll_usart.h"
#include "stm32g4xx_ll_utils.h"
#endif

/* ############################## assert_param ############################# */
#define assert_param(expr) ((void)0U)

#ifdef __cplusplus
}
#endif

#endif /* STM32G4xx_HAL_CONF_H */
