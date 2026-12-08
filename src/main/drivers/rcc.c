/*
 * 本文件属于 INAV / Cleanflight 项目。
 *
 * G4 PORT：INAV 上游的 rcc.c 里，STM32G4 被显式排除在 AHB1/AHB2/APB1 的
 * switch 分支之外（上游只用它做过极简验证，RCC 使能实际是空操作）。
 * G4 的 APB1 时钟使能寄存器拆成 APB1ENR1 / APB1ENR2，所以这里为 G4
 * 单独提供一份实现，其它系列不受影响（本仓库只编 G4 target）。
 *
 * rccPeriphTag_t 的编码方式见 drivers/rcc.h：
 *   bit[31:5] = 寄存器编号(rcc_reg)，bit[4:0] = 位号
 */

#include "build/debug.h"
#include "platform.h"
#include "rcc.h"

#define RCC_BIT_CMD(ptr, mask, state)       do { if (state != DISABLE) { ptr |= mask; } else { ptr &= ~mask; } } while(0)

void RCC_ClockCmd(rccPeriphTag_t periphTag, FunctionalState NewState)
{
    int tag = periphTag >> 5;
    uint32_t mask = 1 << (periphTag & 0x1f);

    switch (tag) {
        case RCC_AHB1:
            RCC_BIT_CMD(RCC->AHB1ENR, mask, NewState);
            break;

        case RCC_AHB2:
            RCC_BIT_CMD(RCC->AHB2ENR, mask, NewState);
            break;

        case RCC_APB1:
            /* G4: 外设时钟分散在 APB1ENR1 / APB1ENR2 两个寄存器里。
             * rcc.h 里 RCC_APB1() 统一按 APB1ENR1_ 名称展开；ENR2 上的外设
             * （UCPD、I2C4 等 INAV 不用）不在此处理。 */
            RCC_BIT_CMD(RCC->APB1ENR1, mask, NewState);
            break;

        case RCC_APB2:
            RCC_BIT_CMD(RCC->APB2ENR, mask, NewState);
            break;

        default:
            /* RCC_EMPTY（未使用的外设）等：不做任何事 */
            break;
    }
}

void RCC_ResetCmd(rccPeriphTag_t periphTag, FunctionalState NewState)
{
    int tag = periphTag >> 5;
    uint32_t mask = 1 << (periphTag & 0x1f);

    switch (tag) {
        case RCC_AHB1:
            RCC_BIT_CMD(RCC->AHB1RSTR, mask, NewState);
            break;

        case RCC_AHB2:
            RCC_BIT_CMD(RCC->AHB2RSTR, mask, NewState);
            break;

        case RCC_APB1:
            RCC_BIT_CMD(RCC->APB1RSTR1, mask, NewState);
            break;

        case RCC_APB2:
            RCC_BIT_CMD(RCC->APB2RSTR, mask, NewState);
            break;

        default:
            break;
    }
}
