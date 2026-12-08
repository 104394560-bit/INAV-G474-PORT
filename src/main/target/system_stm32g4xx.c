/*
 * STM32G474 时钟树 —— G4 PORT 手写实现
 *
 * 板子无外部晶振（HSE=0），由 HSI16 经 PLL 倍频：
 *     HSI16 (16MHz) --/M=4--> 4MHz --*N=72--> 288MHz(VCO) --/R=2--> 144MHz SYSCLK
 *                                              \--/Q=6--> 48MHz  USB
 *     AHB /1 = 144MHz, APB1 /1 = 144MHz, APB2 /1 = 144MHz
 *
 * 重要：本函数在 Reset_Handler 中、main() 之前执行，此时 HAL_Init() 尚未
 * 运行，SysTick 也没有启动。绝不能在这里调用 HAL_RCC_OscConfig() 或
 * HAL_RCC_ClockConfig()：这两个 HAL API 用 HAL_GetTick() 做超时判断，
 * 而启动阶段 tick 不递增，最终会死等或死循环。run#18 烧录成功却无 USB
 * 就是此问题。以下全部使用 CMSIS 寄存器 + 本地忙等超时。
 */

#include <stdint.h>

#include "stm32g4xx.h"

extern uint32_t isr_vector_table_base;

uint32_t SystemCoreClock = 16000000U;

const uint8_t AHBPrescTable[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9 };
const uint8_t APBPrescTable[8]  = { 0, 0, 0, 0, 1, 2, 3, 4 };

#define PLL_M   4U
#define PLL_N   72U
#define PLL_Q   6U
#define PLL_R   2U
#define CLOCK_TIMEOUT  1000000U

/* run#21 启动诊断：PC14/PC15 两颗 LED 反向闪烁，code 次。
 * 1=Reset/SystemInit 入口；2=144MHz 时钟完成；3=INAV init 入口；
 * 4=即将初始化 USB；5=USB 初始化已返回。 */
void g4BootDiag(unsigned code)
{
    const uint32_t mask = (1U << 14) | (1U << 15);
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
    (void)RCC->AHB2ENR;
    GPIOC->MODER = (GPIOC->MODER & ~(3U << 28) & ~(3U << 30))
                 | (1U << 28) | (1U << 30);
    GPIOC->OTYPER &= ~mask;
    GPIOC->OSPEEDR |= (3U << 28) | (3U << 30);
    GPIOC->PUPDR &= ~(3U << 28) & ~(3U << 30);

    for (unsigned n = 0; n < code * 2U; n++) {
        GPIOC->ODR ^= mask;
        volatile uint32_t d = SystemCoreClock / 1000000U * 80000U;
        while (d-- != 0U) { __NOP(); }
    }
    GPIOC->ODR &= ~mask;
    volatile uint32_t pause = SystemCoreClock / 1000000U * 250000U;
    while (pause-- != 0U) { __NOP(); }
}

static uint32_t clockWaitReady(volatile uint32_t *reg, uint32_t mask)
{
    uint32_t timeout = CLOCK_TIMEOUT;
    while (((*reg & mask) == 0U) && (timeout-- != 0U)) {
        __NOP();
    }
    return ((*reg & mask) != 0U) ? 1U : 0U;
}

/* SWS 是两位状态码，不能像 RDY 那样只判断“非零”：HSI=01、HSE=10、
 * PLL=11。必须等两位都等于目标值，才算真正切换完成。 */
static uint32_t clockWaitSysclk(uint32_t status)
{
    uint32_t timeout = CLOCK_TIMEOUT;
    while (((RCC->CFGR & RCC_CFGR_SWS) != status) &&
           (timeout-- != 0U)) {
        __NOP();
    }
    return ((RCC->CFGR & RCC_CFGR_SWS) == status) ? 1U : 0U;
}

void SystemInit(void)
{
    g4BootDiag(1);
#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
    SCB->CPACR |= ((3UL << (10 * 2)) | (3UL << (11 * 2)));
#endif

    /* 从 HSI16 开始，先确保 PLL 关闭，避免从异常时钟状态恢复时死锁。 */
    RCC->CR |= RCC_CR_HSION;
    if (!clockWaitReady(&RCC->CR, RCC_CR_HSIRDY)) {
        while (1) { }
    }

    /* 若从 ROM DFU 跳转进来时 PLL 仍在运行，先切回 HSI 并等 SWS 确认，
     * 再关闭和重配 PLL；不可在 PLL 仍为系统时钟时直接改 PLLCFGR。 */
    RCC->CFGR = RCC_CFGR_SW_HSI
              | RCC_CFGR_HPRE_DIV1
              | RCC_CFGR_PPRE1_DIV1
              | RCC_CFGR_PPRE2_DIV1;
    if (!clockWaitSysclk(RCC_CFGR_SWS_HSI)) {
        while (1) { }
    }
    RCC->CR &= ~RCC_CR_PLLON;
    {
        uint32_t timeout = CLOCK_TIMEOUT;
        while (((RCC->CR & RCC_CR_PLLRDY) != 0U) && (timeout-- != 0U)) {
            __NOP();
        }
        if ((RCC->CR & RCC_CR_PLLRDY) != 0U) {
            while (1) { }
        }
    }
    RCC->CR &= ~(RCC_CR_HSEON | RCC_CR_CSSON);
    RCC->CIER = 0x00000000U;

    /* HSI16 /4 = 4MHz；4MHz *72 = 288MHz VCO；/R2 = 144MHz SYSCLK；
     * /Q6 = 48MHz USB。G4 的 PLL 分频字段采用“实际值减 2/减 1”编码。
     * PLLQEN/PLLREN 是 G4 新增的输出使能位，缺少它们即使 PLLRDY=1，
     * PLLQ/PLLR 也不会有时钟输出，USB 与 SYSCLK 都无法工作。 */
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI
                 | RCC_PLLCFGR_PLLQEN
                 | RCC_PLLCFGR_PLLREN
                 | ((PLL_M - 1U) << RCC_PLLCFGR_PLLM_Pos)
                 | (PLL_N << RCC_PLLCFGR_PLLN_Pos)
                 | ((PLL_Q - 1U) << RCC_PLLCFGR_PLLQ_Pos)
                 | ((PLL_R - 2U) << RCC_PLLCFGR_PLLR_Pos);
    RCC->CR |= RCC_CR_PLLON;
    if (!clockWaitReady(&RCC->CR, RCC_CR_PLLRDY)) {
        while (1) { }
    }

    /* 切到 144MHz 前配置 Flash 等待周期与预取。G474 Range1 上限 150MHz，
     * 170MHz 需 Range2；这里保持默认 Range1，4 个等待周期足够。 */
    FLASH->ACR = FLASH_ACR_LATENCY_4WS | FLASH_ACR_PRFTEN;

    RCC->CFGR = RCC_CFGR_SW_PLL
              | RCC_CFGR_HPRE_DIV1
              | RCC_CFGR_PPRE1_DIV1
              | RCC_CFGR_PPRE2_DIV1;
    if (!clockWaitSysclk(RCC_CFGR_SWS_PLL)) {
        while (1) { }
    }

    SystemCoreClock = 144000000U;
    SCB->VTOR = (uint32_t)&isr_vector_table_base;
    g4BootDiag(2);
}
