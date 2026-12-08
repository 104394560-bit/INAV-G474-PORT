/*
 * 本文件属于 INAV 项目。
 *
 * G4 PORT：STM32G474 的定时器表。
 *
 * G474 实际只有 12 个定时器：TIM1..TIM8 + TIM15/TIM16/TIM17 + TIM20。
 * 没有 TIM9..TIM14（F7 有），所以不能直接沿用 F7 的 14 项表。
 * 槽位映射见 drivers/timer.h 的 TIMER_INDEX()：
 *     TIM1..TIM8 -> 0..7      TIM15..TIM17 -> 8..10      TIM20 -> 11
 *
 * IRQ 分组与 F7 不同（G4 每个定时器有独立的 UP/CC IRQ）：
 *     TIM1  : TIM1_CC + TIM1_UP_TIM16（TIM1 更新与 TIM16 共用向量）
 *     TIM8  : TIM8_CC + TIM8_UP
 *     TIM15 : TIM1_BRK_TIM15     TIM16 : TIM1_UP_TIM16
 *     TIM17 : TIM1_TRG_COM_TIM17 TIM20 : TIM20_UP
 * TIM6/TIM7 是基本定时器（无捕获比较通道），irq 填 0。
 */

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#include "common/utils.h"

#include "drivers/io.h"
#include "drivers/rcc.h"
#include "drivers/time.h"
#include "drivers/nvic.h"
#include "drivers/timer.h"
#include "drivers/timer_impl.h"

#include "stm32g4xx.h"

const timerDef_t timerDefinitions[HARDWARE_TIMER_DEFINITION_COUNT] = {
    [TIMER_INDEX(1)]  = { .tim = TIM1,  .rcc = RCC_APB2(TIM1),  .irq = TIM1_CC_IRQn,           .secondIrq = TIM1_UP_TIM16_IRQn },
    [TIMER_INDEX(2)]  = { .tim = TIM2,  .rcc = RCC_APB1(TIM2),  .irq = TIM2_IRQn },
    [TIMER_INDEX(3)]  = { .tim = TIM3,  .rcc = RCC_APB1(TIM3),  .irq = TIM3_IRQn },
    [TIMER_INDEX(4)]  = { .tim = TIM4,  .rcc = RCC_APB1(TIM4),  .irq = TIM4_IRQn },
    [TIMER_INDEX(5)]  = { .tim = TIM5,  .rcc = RCC_APB1(TIM5),  .irq = TIM5_IRQn },
    [TIMER_INDEX(6)]  = { .tim = TIM6,  .rcc = RCC_APB1(TIM6),  .irq = 0 },
    [TIMER_INDEX(7)]  = { .tim = TIM7,  .rcc = RCC_APB1(TIM7),  .irq = 0 },
    [TIMER_INDEX(8)]  = { .tim = TIM8,  .rcc = RCC_APB2(TIM8),  .irq = TIM8_CC_IRQn,           .secondIrq = TIM8_UP_IRQn },
    [TIMER_INDEX(15)] = { .tim = TIM15, .rcc = RCC_APB2(TIM15), .irq = TIM1_BRK_TIM15_IRQn },
    [TIMER_INDEX(16)] = { .tim = TIM16, .rcc = RCC_APB2(TIM16), .irq = TIM1_UP_TIM16_IRQn },
    [TIMER_INDEX(17)] = { .tim = TIM17, .rcc = RCC_APB2(TIM17), .irq = TIM1_TRG_COM_TIM17_IRQn },
    [TIMER_INDEX(20)] = { .tim = TIM20, .rcc = RCC_APB2(TIM20), .irq = TIM20_UP_IRQn },
};

// 表必须是满的：timerCtx[] 的每个槽位都要有定义
STATIC_ASSERT(TIMER_INDEX(20) == HARDWARE_TIMER_DEFINITION_COUNT - 1, timer_definition_table_size_mismatch);

uint32_t timerClock(TIM_TypeDef *tim)
{
    UNUSED(tim);
    // G4: TIM1/TIM8/TIM15-17/TIM20 挂在 APB2，其余挂 APB1，APB 预分频为 /1
    // 时定时器时钟 == SystemCoreClock；分频不为 1 时 HAL 的
    // __HAL_RCC_GET_TIM_CLOCK 才需要考虑 x2。本板 APB1/APB2 都是 /1。
    return SystemCoreClock;
}

_TIM_IRQ_HANDLER(TIM1_CC_IRQHandler, 1);
_TIM_IRQ_HANDLER2(TIM1_UP_TIM16_IRQHandler, 1, 16);
_TIM_IRQ_HANDLER(TIM1_BRK_TIM15_IRQHandler, 15);
_TIM_IRQ_HANDLER(TIM1_TRG_COM_TIM17_IRQHandler, 17);

_TIM_IRQ_HANDLER(TIM2_IRQHandler, 2);
_TIM_IRQ_HANDLER(TIM3_IRQHandler, 3);
_TIM_IRQ_HANDLER(TIM4_IRQHandler, 4);
_TIM_IRQ_HANDLER(TIM5_IRQHandler, 5);

_TIM_IRQ_HANDLER(TIM8_CC_IRQHandler, 8);
_TIM_IRQ_HANDLER(TIM8_UP_IRQHandler, 8);

_TIM_IRQ_HANDLER(TIM20_UP_IRQHandler, 20);
