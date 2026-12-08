/*
 * G4 定时器 / 引脚映射表（INAV 格式）
 *
 * AF 表数据来自 Betaflight 的 src/main/target/timer_def.h 中 `#elif defined(STM32G4)`
 * 块 —— G4 的 AF 编号与 F7 完全不同（例如 PA8 的 TIM1_CH1 在 G4 上是 AF6，
 * 在 F7 上是 AF1），因此这张表不能沿用 F7 版本，必须用 G4 的真实编号。
 * 已逐项核对：D(af, tim) 展开为 GPIO_AF<af>_TIM<tim>，与 RM0440 的 AF 表一致。
 *
 * DMA 部分：本版暂不提供 timer → DMA 的映射（G4 的 DMAMUX request 编号表
 * 还需逐项核对，且 INAV 的 DMA_TAG 体系是 channel+request 模型）。
 * 所有 DEF_TIM_DMA__BTCH_* 均置为 NONE → DMA_NONE。
 * 影响面：timerPWM 的 DMA 加速（DShot DMA 输出）不可用；
 *        普通 PWM、非 DMA 的 DShot、以及所有输入捕获均不受影响。
 * 待基础固件编译通过后，再按 RM0440 Table "DMAMUX1 request mapping" 补齐。
 */

#pragma once

#define timerDMASafeType_t  uint32_t

#define DEF_TIM_DMAMAP__D(dma, stream, channel)         DMA_TAG(dma, stream, channel)
#define DEF_TIM_DMAMAP__NONE                            DMA_NONE

#define DEF_TIM(tim, ch, pin, usage, flags, dmavar)     { tim, IO_TAG(pin), DEF_TIM_CHNL_ ## ch, DEF_TIM_OUTPUT(ch) | flags, IOCFG_AF_PP, DEF_TIM_AF(TCH_## tim ## _ ## ch, pin), usage, DEF_TIM_DMAMAP(dmavar, tim ## _ ## ch) }

// AF mappings
#define DEF_TIM_AF(timch, pin)        CONCAT(DEF_TIM_AF__, DEF_TIM_AF__ ## pin ## __ ## timch)
#define DEF_TIM_AF__D(af_n, tim_n)    GPIO_AF ## af_n ## _TIM ## tim_n

/* ---------------------------------------------------------------------------
 * Timer -> DMA 映射（DSHOT 必需）
 *
 * D(DMAx, channel, dmamux_request)。G4 的 DMAMUX 允许任意 channel 接任意请求，
 * 所以这里按"固定分配、互不冲突"来选通道（请求号用 HAL 的 DMA_REQUEST_* 宏）：
 *
 *   DMA1_Ch1  ADC1                （电池电压/电流，见 adc_stm32g4xx.c）
 *   DMA1_Ch2  TIM3_CH3  -> 电机 1 (PB0)
 *   DMA1_Ch3  TIM3_CH4  -> 电机 2 (PB1)
 *   DMA1_Ch4  TIM4_CH1  -> 电机 3 (PB6)
 *   DMA1_Ch5  TIM1_CH1  -> 电机 4 (PC13, 互补通道 CH1N 共用 CH1 的 DMA 请求)
 *
 * 其余通道仍为 NONE：本板没有 PWM 输入捕获，也没有 DSHOT_DMAR 的需求，
 * 保留 NONE 可以避免和串口/SPI 将来启用 DMA 时抢通道。
 * ------------------------------------------------------------------------ */

#define DEF_TIM_DMA__BTCH_TIM1_CH1           D(1, 5, DMA_REQUEST_TIM1_CH1)
#define DEF_TIM_DMA__BTCH_TIM1_CH2           NONE
#define DEF_TIM_DMA__BTCH_TIM1_CH3           NONE
#define DEF_TIM_DMA__BTCH_TIM1_CH4           NONE
#define DEF_TIM_DMA__BTCH_TIM2_CH1           NONE
#define DEF_TIM_DMA__BTCH_TIM2_CH2           NONE
#define DEF_TIM_DMA__BTCH_TIM2_CH3           NONE
#define DEF_TIM_DMA__BTCH_TIM2_CH4           NONE
#define DEF_TIM_DMA__BTCH_TIM3_CH1           NONE
#define DEF_TIM_DMA__BTCH_TIM3_CH2           NONE
#define DEF_TIM_DMA__BTCH_TIM3_CH3           D(1, 2, DMA_REQUEST_TIM3_CH3)
#define DEF_TIM_DMA__BTCH_TIM3_CH4           D(1, 3, DMA_REQUEST_TIM3_CH4)
#define DEF_TIM_DMA__BTCH_TIM4_CH1           D(1, 4, DMA_REQUEST_TIM4_CH1)
#define DEF_TIM_DMA__BTCH_TIM4_CH2           NONE
#define DEF_TIM_DMA__BTCH_TIM4_CH3           NONE
#define DEF_TIM_DMA__BTCH_TIM4_CH4           NONE
#define DEF_TIM_DMA__BTCH_TIM5_CH1           NONE
#define DEF_TIM_DMA__BTCH_TIM5_CH2           NONE
#define DEF_TIM_DMA__BTCH_TIM5_CH3           NONE
#define DEF_TIM_DMA__BTCH_TIM5_CH4           NONE
#define DEF_TIM_DMA__BTCH_TIM8_CH1           NONE
#define DEF_TIM_DMA__BTCH_TIM8_CH2           NONE
#define DEF_TIM_DMA__BTCH_TIM8_CH3           NONE
#define DEF_TIM_DMA__BTCH_TIM8_CH4           NONE
#define DEF_TIM_DMA__BTCH_TIM15_CH1          NONE
#define DEF_TIM_DMA__BTCH_TIM15_CH2          NONE
#define DEF_TIM_DMA__BTCH_TIM16_CH1          NONE
#define DEF_TIM_DMA__BTCH_TIM17_CH1          NONE
#define DEF_TIM_DMA__BTCH_TIM20_CH1          NONE
#define DEF_TIM_DMA__BTCH_TIM20_CH2          NONE
#define DEF_TIM_DMA__BTCH_TIM20_CH3          NONE
#define DEF_TIM_DMA__BTCH_TIM20_CH4          NONE
#define DEF_TIM_DMA__BTCH_TIM1_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM2_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM3_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM4_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM5_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM6_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM7_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM8_UP            NONE
#define DEF_TIM_DMA__BTCH_TIM15_UP           NONE
#define DEF_TIM_DMA__BTCH_TIM16_UP           NONE
#define DEF_TIM_DMA__BTCH_TIM17_UP           NONE
#define DEF_TIM_DMA__BTCH_TIM20_UP           NONE

/* ---------------------------------------------------------------------------
 * AF 表：引脚 -> 定时器通道 -> AF 编号
 * ------------------------------------------------------------------------ */

// PORTO
#define DEF_TIM_AF__NONE__TCH_TIM1_CH1     D(6, 1)
#define DEF_TIM_AF__NONE__TCH_TIM1_CH2     D(6, 1)
#define DEF_TIM_AF__NONE__TCH_TIM1_CH3     D(6, 1)
#define DEF_TIM_AF__NONE__TCH_TIM1_CH4     D(6, 1)
#define DEF_TIM_AF__NONE__TCH_TIM8_CH1     D(3, 8)
#define DEF_TIM_AF__NONE__TCH_TIM8_CH2     D(3, 8)
#define DEF_TIM_AF__NONE__TCH_TIM8_CH3     D(3, 8)
#define DEF_TIM_AF__NONE__TCH_TIM8_CH4     D(3, 8)

// PORTA
#define DEF_TIM_AF__PA0__TCH_TIM2_CH1     D(1, 2)
#define DEF_TIM_AF__PA0__TCH_TIM5_CH1     D(2, 5)
#define DEF_TIM_AF__PA1__TCH_TIM15_CH1N   D(9, 15)
#define DEF_TIM_AF__PA1__TCH_TIM2_CH2     D(1, 2)
#define DEF_TIM_AF__PA1__TCH_TIM5_CH2     D(2, 5)
#define DEF_TIM_AF__PA10__TCH_TIM1_CH3    D(6, 1)
#define DEF_TIM_AF__PA10__TCH_TIM2_CH4    D(10, 2)
#define DEF_TIM_AF__PA11__TCH_TIM1_CH1N   D(6, 1)
#define DEF_TIM_AF__PA11__TCH_TIM1_CH4    D(11, 1)
#define DEF_TIM_AF__PA11__TCH_TIM4_CH1    D(10, 4)
#define DEF_TIM_AF__PA12__TCH_TIM16_CH1   D(1, 16)
#define DEF_TIM_AF__PA12__TCH_TIM1_CH2N   D(6, 1)
#define DEF_TIM_AF__PA12__TCH_TIM4_CH2    D(10, 4)
#define DEF_TIM_AF__PA13__TCH_TIM16_CH1N  D(1, 16)
#define DEF_TIM_AF__PA13__TCH_TIM4_CH3    D(10, 4)
#define DEF_TIM_AF__PA14__TCH_TIM8_CH2     D(5, 8)
#define DEF_TIM_AF__PA15__TCH_TIM2_CH1    D(1, 2)
#define DEF_TIM_AF__PA15__TCH_TIM8_CH1     D(2, 8)
#define DEF_TIM_AF__PA2__TCH_TIM15_CH1    D(9, 15)
#define DEF_TIM_AF__PA2__TCH_TIM2_CH3     D(1, 2)
#define DEF_TIM_AF__PA2__TCH_TIM5_CH3     D(2, 5)
#define DEF_TIM_AF__PA3__TCH_TIM15_CH2    D(9, 15)
#define DEF_TIM_AF__PA3__TCH_TIM2_CH4     D(1, 2)
#define DEF_TIM_AF__PA3__TCH_TIM5_CH4     D(2, 5)
#define DEF_TIM_AF__PA4__TCH_TIM3_CH2     D(2, 3)
#define DEF_TIM_AF__PA5__TCH_TIM2_CH1     D(1, 2)
#define DEF_TIM_AF__PA6__TCH_TIM16_CH1    D(1, 16)
#define DEF_TIM_AF__PA6__TCH_TIM3_CH1     D(2, 3)
#define DEF_TIM_AF__PA7__TCH_TIM17_CH1    D(1, 17)
#define DEF_TIM_AF__PA7__TCH_TIM1_CH1N    D(6, 1)
#define DEF_TIM_AF__PA7__TCH_TIM3_CH2     D(2, 3)
#define DEF_TIM_AF__PA7__TCH_TIM8_CH1N    D(4, 8)
#define DEF_TIM_AF__PA8__TCH_TIM1_CH1     D(6, 1)
#define DEF_TIM_AF__PA9__TCH_TIM1_CH2     D(6, 1)
#define DEF_TIM_AF__PA9__TCH_TIM2_CH3     D(10, 2)

// PORTB
#define DEF_TIM_AF__PB0__TCH_TIM1_CH2N    D(6, 1)
#define DEF_TIM_AF__PB0__TCH_TIM3_CH3     D(2, 3)
#define DEF_TIM_AF__PB0__TCH_TIM8_CH2N    D(4, 8)
#define DEF_TIM_AF__PB1__TCH_TIM1_CH3N    D(6, 1)
#define DEF_TIM_AF__PB1__TCH_TIM3_CH4     D(2, 3)
#define DEF_TIM_AF__PB1__TCH_TIM8_CH3N    D(4, 8)
#define DEF_TIM_AF__PB10__TCH_TIM2_CH3    D(1, 2)
#define DEF_TIM_AF__PB11__TCH_TIM2_CH4    D(1, 2)
#define DEF_TIM_AF__PB13__TCH_TIM1_CH1N   D(6, 1)
#define DEF_TIM_AF__PB14__TCH_TIM15_CH1   D(1, 15)
#define DEF_TIM_AF__PB14__TCH_TIM1_CH2N   D(6, 1)
#define DEF_TIM_AF__PB15__TCH_TIM15_CH1N  D(2, 15)
#define DEF_TIM_AF__PB15__TCH_TIM15_CH2   D(1, 15)
#define DEF_TIM_AF__PB15__TCH_TIM1_CH3N   D(4, 1)
#define DEF_TIM_AF__PB2__TCH_TIM20_CH1    D(3, 20)
#define DEF_TIM_AF__PB2__TCH_TIM5_CH1     D(2, 5)
#define DEF_TIM_AF__PB3__TCH_TIM2_CH2     D(1, 2)
#define DEF_TIM_AF__PB3__TCH_TIM8_CH1N    D(4, 8)
#define DEF_TIM_AF__PB4__TCH_TIM16_CH1    D(1, 16)
#define DEF_TIM_AF__PB4__TCH_TIM3_CH1     D(2, 3)
#define DEF_TIM_AF__PB4__TCH_TIM8_CH2N    D(4, 8)
#define DEF_TIM_AF__PB5__TCH_TIM17_CH1    D(10, 17)
#define DEF_TIM_AF__PB5__TCH_TIM3_CH2     D(2, 3)
#define DEF_TIM_AF__PB5__TCH_TIM8_CH3N    D(3, 8)
#define DEF_TIM_AF__PB6__TCH_TIM16_CH1N   D(1, 16)
#define DEF_TIM_AF__PB6__TCH_TIM4_CH1     D(2, 4)
#define DEF_TIM_AF__PB6__TCH_TIM8_CH1     D(5, 8)
#define DEF_TIM_AF__PB7__TCH_TIM17_CH1N   D(1, 17)
#define DEF_TIM_AF__PB7__TCH_TIM3_CH4     D(10, 3)
#define DEF_TIM_AF__PB7__TCH_TIM4_CH2     D(2, 4)
#define DEF_TIM_AF__PB8__TCH_TIM16_CH1    D(1, 16)
#define DEF_TIM_AF__PB8__TCH_TIM4_CH3     D(2, 4)
#define DEF_TIM_AF__PB8__TCH_TIM8_CH2     D(10, 8)
#define DEF_TIM_AF__PB9__TCH_TIM17_CH1    D(1, 17)
#define DEF_TIM_AF__PB9__TCH_TIM1_CH3N    D(12, 1)
#define DEF_TIM_AF__PB9__TCH_TIM4_CH4     D(2, 4)
#define DEF_TIM_AF__PB9__TCH_TIM8_CH3     D(10, 8)

// PORTC
#define DEF_TIM_AF__PC0__TCH_TIM1_CH1     D(2, 1)
#define DEF_TIM_AF__PC1__TCH_TIM1_CH2     D(2, 1)
#define DEF_TIM_AF__PC10__TCH_TIM8_CH1N   D(4, 8)
#define DEF_TIM_AF__PC11__TCH_TIM8_CH2N   D(4, 8)
#define DEF_TIM_AF__PC12__TCH_TIM5_CH2    D(1, 5)
#define DEF_TIM_AF__PC12__TCH_TIM8_CH3N   D(4, 8)
#define DEF_TIM_AF__PC13__TCH_TIM1_CH1N   D(4, 1)
#define DEF_TIM_AF__PC13__TCH_TIM8_CH4N   D(6, 8)
#define DEF_TIM_AF__PC2__TCH_TIM1_CH3     D(2, 1)
#define DEF_TIM_AF__PC2__TCH_TIM20_CH2    D(6, 20)
#define DEF_TIM_AF__PC3__TCH_TIM1_CH4     D(2, 1)
#define DEF_TIM_AF__PC5__TCH_TIM1_CH4N    D(6, 1)
#define DEF_TIM_AF__PC6__TCH_TIM3_CH1     D(2, 3)
#define DEF_TIM_AF__PC6__TCH_TIM8_CH1     D(4, 8)
#define DEF_TIM_AF__PC7__TCH_TIM3_CH2     D(2, 3)
#define DEF_TIM_AF__PC7__TCH_TIM8_CH2     D(4, 8)
#define DEF_TIM_AF__PC8__TCH_TIM20_CH3    D(6, 20)
#define DEF_TIM_AF__PC8__TCH_TIM3_CH3     D(2, 3)
#define DEF_TIM_AF__PC8__TCH_TIM8_CH3     D(4, 8)
#define DEF_TIM_AF__PC9__TCH_TIM3_CH4     D(2, 3)
#define DEF_TIM_AF__PC9__TCH_TIM8_CH4     D(4, 8)
