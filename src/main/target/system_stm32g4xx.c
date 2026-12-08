/*
 * STM32G474 时钟树 —— G4 PORT 手写实现
 *
 * 板子无外部晶振（HSE=0）：
 *   HSI16 (16MHz) --/M=4--> 4MHz --*N=72--> 288MHz(VCO) --/R=2--> 144MHz SYSCLK
 *   HSI48 -------------------------------------------------------------> 48MHz USB
 *   AHB /1 = 144MHz, APB1 /1 = 144MHz, APB2 /1 = 144MHz
 *
 * 重要：
 * 1) 本函数在 Reset_Handler 中、main() 之前执行，HAL_Init() / SysTick 尚未
 *    启动，绝不能调用 HAL_RCC_OscConfig() / HAL_RCC_ClockConfig() 这类依赖
 *    HAL_GetTick() 的 API。全部使用 CMSIS 寄存器 + 本地忙等。
 * 2) G4 的 USB 是独立的 48MHz 时钟域。Betaflight 4.5.1 的 BETAFPVG473
 *    在同一块无晶振板上使用 HSI48 + CRS(USB SOF) 校准，并用
 *    RCC_USBCLKSOURCE_HSI48 选择 USB 时钟。run#17–#21 只配置了 PLLQ，
 *    既没开 HSI48，也没明确设置 RCC->CCIPR 的 CLK48SEL，USB 外设拿不到
 *    有效时钟，因此烧录成功却不枚举 COM 口。这里按 BF 已验证方案补齐。
 */

#include <stdint.h>

#include "stm32g4xx.h"

extern uint32_t isr_vector_table_base;

uint32_t SystemCoreClock = 16000000U;

const uint8_t AHBPrescTable[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9 };
const uint8_t APBPrescTable[8]  = { 0, 0, 0, 0, 1, 2, 3, 4 };

#define PLL_M          4U
#define PLL_N          72U
#define PLL_Q          6U
#define PLL_R          2U
#define CLOCK_TIMEOUT  1000000U

static uint32_t clockWaitReady(volatile uint32_t *reg, uint32_t mask)
{
    uint32_t timeout = CLOCK_TIMEOUT;
    while (((*reg & mask) == 0U) && (timeout-- != 0U)) {
        __NOP();
    }
    return ((*reg & mask) != 0U) ? 1U : 0U;
}

/* SWS 是两位状态码（HSI=01、HSE=10、PLL=11），必须精确比较，
 * 不能像 RDY 位那样只判断非零。 */
static uint32_t clockWaitSysclk(uint32_t status)
{
    uint32_t timeout = CLOCK_TIMEOUT;
    while (((RCC->CFGR & RCC_CFGR_SWS) != status) && (timeout-- != 0U)) {
        __NOP();
    }
    return ((RCC->CFGR & RCC_CFGR_SWS) == status) ? 1U : 0U;
}

/* G4 USB 48MHz 时钟：HSI48 + CRS 以 USB SOF 自动校准。
 * 与 BF 4.5.1 SystemClock_Config() 中的以下配置等价：
 *   HSI48State = RCC_HSI48_ON
 *   UsbClockSelection = RCC_USBCLKSOURCE_HSI48  (CCIPR.CLK48SEL = 00)
 *   HAL_RCCEx_CRSConfig(Source=USB, Div1, Reload=47999, ErrorLimit=34, Trim=32)
 * ADC12/345 数字时钟同时选 SYSCLK（否则 CCIPR 复位值 00 = NONE）。 */
static void usbClockInit(void)
{
    RCC->CRRCR |= RCC_CRRCR_HSI48ON;
    if (!clockWaitReady(&RCC->CRRCR, RCC_CRRCR_HSI48RDY)) {
        while (1) { }
    }

    RCC->CCIPR = (RCC->CCIPR & ~(RCC_CCIPR_CLK48SEL |
                                 RCC_CCIPR_ADC12SEL |
                                 RCC_CCIPR_ADC345SEL))
               | RCC_CCIPR_ADC12SEL_1
               | RCC_CCIPR_ADC345SEL_1;

    /* CRS 时钟与复位 */
    RCC->APB1ENR1 |= RCC_APB1ENR1_CRSEN;
    (void)RCC->APB1ENR1;
    RCC->APB1RSTR1 |= RCC_APB1RSTR1_CRSRST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_CRSRST;

    /* SYNCSRC=10(USB SOF), SYNCDIV=000, SYNCSPOL=0,
     * RELOAD=48000000/1000-1, FELIM=34 */
    CRS->CFGR = CRS_CFGR_SYNCSRC_1
              | ((48000000U / 1000U) - 1U)
              | (34U << CRS_CFGR_FELIM_Pos);

    CRS->CR = (CRS->CR & ~CRS_CR_TRIM) | (32U << CRS_CR_TRIM_Pos);
    CRS->CR |= CRS_CR_AUTOTRIMEN | CRS_CR_CEN;
}

void SystemInit(void)
{
#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
    SCB->CPACR |= ((3UL << (10 * 2)) | (3UL << (11 * 2)));
#endif

    /* 从 HSI16 开始，先确保 PLL 关闭，避免从 ROM DFU 跳转时的时钟状态死锁。 */
    RCC->CR |= RCC_CR_HSION;
    if (!clockWaitReady(&RCC->CR, RCC_CR_HSIRDY)) {
        while (1) { }
    }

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

    /* HSI16 /4 = 4MHz；4MHz *72 = 288MHz VCO；/R2 = 144MHz SYSCLK。
     * PLLQEN 保留与 BF 一致；USB 实际使用 HSI48，不依赖 PLLQ 精度。 */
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

    /* G474 Range1 在 144MHz 下 4 个等待周期足够。 */
    FLASH->ACR = FLASH_ACR_LATENCY_4WS | FLASH_ACR_PRFTEN;

    RCC->CFGR = RCC_CFGR_SW_PLL
              | RCC_CFGR_HPRE_DIV1
              | RCC_CFGR_PPRE1_DIV1
              | RCC_CFGR_PPRE2_DIV1;
    if (!clockWaitSysclk(RCC_CFGR_SWS_PLL)) {
        while (1) { }
    }

    usbClockInit();

    SystemCoreClock = 144000000U;
    SCB->VTOR = (uint32_t)&isr_vector_table_base;
}
