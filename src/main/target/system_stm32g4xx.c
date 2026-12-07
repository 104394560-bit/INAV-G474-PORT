/*
 * STM32G474 时钟树 —— G4 PORT 手写实现
 *
 * 板子无外部晶振（HSE=0），由 HSI16 经 PLL 倍频到 168MHz：
 *     HSI16 (16MHz) --/M=4--> 4MHz --*N=84--> 336MHz(VCO) --/R=2--> 168MHz SYSCLK
 *     AHB /1 = 168MHz, APB1 /1 = 168MHz, APB2 /1 = 168MHz
 *
 * 参考：Betaflight src/platform/STM32 的 G4 SystemClock_Config、
 *       ST STM32G4xx HAL RCC 例程。寄存器名随 HAL 版本可能有差异，
 *       首轮编译请以 build.log 为准校准（PLLP/PLLR 分频宏、FLASH latency）。
 *
 * 本文件提供 CMSIS 期望的 SystemInit()，在 startup 后、main() 前自动调用。
 */

#include "stm32g4xx.h"
#include "stm32g4xx_hal.h"

/* 由链接脚本/启动文件定义的符号（若 INAV 用其它方式设置向量表，可忽略） */
extern uint32_t _isr_vector_table_base;

#define PLL_M   4
#define PLL_N   84
#define PLL_R   2          /* RCC_PLLR_DIV2 */

void SystemInit(void)
{
    /* FPU 使能（CP10/CP11 全访问）——M4F 必须 */
#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
    SCB->CPACR |= ((3UL << (10 * 2)) | (3UL << (11 * 2)));
#endif

    /* 复位 RCC 到默认（HSI ON, 系统时钟 = HSI16） */
    RCC->CR |= RCC_CR_HSION;
    RCC->CFGR = 0x00000000U;
    RCC->CR &= ~(RCC_CR_HSEON | RCC_CR_CSSON | RCC_CR_PLLON);
    RCC->PLLCFGR = 0x00001000U;      /* 复位值 */
    RCC->CIER = 0x00000000U;          /* 关所有 RCC 中断 */

    /* 用 HAL 配置 PLL（比裸寄存器稳健，HAL 会处理 FLASH latency / 调压器）。
     * 注意：此处 HAL_Init()/SysTick 尚未初始化，故不调用 HAL_InitTick()；
     * SysTick 由 INAV 的 systemInit()/cycleCounterInit() 稍后接管。 */
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState            = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState        = RCC_PLL_ON;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM            = RCC_PLLM_DIV4;      /* 16/4 = 4MHz */
    osc.PLL.PLLN            = 84;                 /* 4*84 = 336MHz VCO */
    osc.PLL.PLLP            = RCC_PLLP_DIV2;
    osc.PLL.PLLQ            = RCC_PLLQ_DIV2;
    osc.PLL.PLLR            = RCC_PLLR_DIV2;      /* 336/2 = 168MHz */
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        while (1) { }                             /* 时钟起振失败：停机，便于 ST-Link 排查 */
    }

    RCC_ClkInitTypeDef clk = {0};
    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                         RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    /* 168MHz 需要 4 WS + 预取；HAL 会按电压范围设置 */
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) != HAL_OK) {
        while (1) { }
    }

    /* 向量表定位到 Flash 起始（INAV 若用自定义向量表会再次设置 VTOR） */
    SCB->VTOR = (uint32_t)&_isr_vector_table_base;
}
