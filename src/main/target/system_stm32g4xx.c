/*
 * STM32G474 时钟树 —— G4 PORT 手写实现
 *
 * 板子无外部晶振（HSE=0），由 HSI16 经 PLL 倍频：
 *     HSI16 (16MHz) --/M=4--> 4MHz --*N=72--> 288MHz(VCO) --/R=2--> 144MHz SYSCLK
 *                                              \--/Q=6--> 48MHz  USB
 *     AHB /1 = 144MHz, APB1 /1 = 144MHz, APB2 /1 = 144MHz
 *
 * 为什么不是 168MHz：168MHz 的 VCO 是 336MHz，PLLQ 只能取 /2 /4 /6 /8，
 * 得不到 USB 需要的 48MHz。改用 VCO=288MHz 后 PLLQ=/6 正好 48MHz，
 * USB FS 时钟直接来自 PLL（不必依赖精度较差的 HSI48 + CRS）。
 * 144MHz 对 INAV 的导航/定点运算完全够用。
 *
 * 参考：Betaflight src/platform/STM32 的 G4 SystemClock_Config、
 *       ST STM32G4xx HAL RCC 例程。寄存器名随 HAL 版本可能有差异，
 *       首轮编译请以 build.log 为准校准（PLLP/PLLR 分频宏、FLASH latency）。
 *
 * 本文件提供 CMSIS 期望的 SystemInit()，在 startup 后、main() 前自动调用。
 */

#include <stdint.h>

#include "stm32g4xx.h"
#include "stm32g4xx_hal.h"

/* 由链接脚本定义的向量表基址（port/src/main/target/link/stm32_flash_g474.ld
 * 里 `PROVIDE (isr_vector_table_base = .)`）。注意没有前导下划线 —— run#11
 * 就是因为我写成了 `_isr_vector_table_base` 而报 undefined reference。 */
extern uint32_t isr_vector_table_base;

/* ---------------------------------------------------------------------------
 * CMSIS 规定由 system_stm32g4xx.c 提供以下三个符号，HAL 的 RCC/GPIO 与 INAV
 * 的 driver/system.c、timer、pwm_output 都在用：
 *     SystemCoreClock   —— 当前 SYSCLK 频率
 *     AHBPrescTable     —— AHB 分频查表
 *     APBPrescTable     —— APB 分频查表
 * 我们的构建只编 HAL 的 Src/ 与 port 自带文件，ST 的 CMSIS 模板
 * （Source/Templates/system_stm32g4xx.c）不进编译，所以必须在这里定义，
 * 否则链接期就是 run#11 里那 52 个 undefined reference。
 * ------------------------------------------------------------------------- */
uint32_t SystemCoreClock = 16000000U;                 /* 复位后 = HSI16 */

const uint8_t AHBPrescTable[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9 };
const uint8_t APBPrescTable[8]  = { 0, 0, 0, 0, 1, 2, 3, 4 };

/* CMSIS 还声明了 SystemCoreClockUpdate()，但 HAL 的 RCC 内部不调用它，
 * INAV 也只在改时钟的场景下才用；当前没有任何目标文件引用它（run#11 的
 * 未定义符号清单里没有），故不实现，避免依赖某些 HAL 版本才有的
 * RCC_PLLCFGR_PLLx_Pos 宏。若后续引用再补。 */

#define PLL_M   4
#define PLL_N   72
#define PLL_R   2          /* 288/2 = 144MHz SYSCLK */
#define PLL_Q   6          /* 288/6 = 48MHz  USB FS */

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
    osc.PLL.PLLN            = PLL_N;              /* 4*72 = 288MHz VCO */
    osc.PLL.PLLP            = RCC_PLLP_DIV2;
    osc.PLL.PLLQ            = RCC_PLLQ_DIV6;      /* 48MHz 给 USB */
    osc.PLL.PLLR            = RCC_PLLR_DIV2;      /* 144MHz SYSCLK */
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
    /* 144MHz 在 Range1 下需要 4 WS（Vcore Range1 上限 150MHz） */
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) != HAL_OK) {
        while (1) { }
    }

    /* HAL/INAV 的 SystemCoreClock 同步到实际 SYSCLK，否则 SysTick 与所有
     * 定时器分频换算都会按 16MHz 算错（run#11 里的 undefined reference
     * 说明这个变量必须由我们提供，值也得对）。 */
    SystemCoreClock = 144000000U;

    /* 向量表定位到 Flash 起始（INAV 若用自定义向量表会再次设置 VTOR） */
    SCB->VTOR = (uint32_t)&isr_vector_table_base;
}
