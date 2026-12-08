/*
 * STM32G4 DMA 驱动 —— G4 PORT 手写实现（channel + DMAMUX）
 *
 * 结构参照 INAV drivers/dma_at32f43x.c（同为 channel+DMAMUX 架构），
 * 寄存器/类型改用 ST G4 CMSIS 命名。
 *
 * G4 有 DMA1/DMA2 各 8 个 channel，共 16 个；DMAMUX1 有 16 个 channel，
 * DMA1_ChannelN -> DMAMUX1_Channel(N-1)，DMA2_ChannelN -> DMAMUX1_Channel(8+N-1)。
 * 每个 DMA channel 在 ISR/IFCR 里占 4 bit，flagsShift = (channel-1)*4。
 *
 * 首轮编译需按 build.log 核对：DMAx_ChannelN_IRQn、DMAMUX1_ChannelN 的确切
 * 宏，以及 dmaMuxEnable() 里 "请求号" 的取值（不同外设的 DMAMUX request id）。
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#include "common/utils.h"
#include "drivers/nvic.h"
#include "drivers/dma.h"
#include "drivers/rcc.h"

/* DMA 描述符表：DMA1_CH1..8, DMA2_CH1..8 */
static dmaChannelDescriptor_t dmaDescriptors[] = {
    [0]  = DEFINE_DMA_CHANNEL(1, 1,  0),
    [1]  = DEFINE_DMA_CHANNEL(1, 2,  4),
    [2]  = DEFINE_DMA_CHANNEL(1, 3,  8),
    [3]  = DEFINE_DMA_CHANNEL(1, 4, 12),
    [4]  = DEFINE_DMA_CHANNEL(1, 5, 16),
    [5]  = DEFINE_DMA_CHANNEL(1, 6, 20),
    [6]  = DEFINE_DMA_CHANNEL(1, 7, 24),
    [7]  = DEFINE_DMA_CHANNEL(1, 8, 28),

    [8]  = DEFINE_DMA_CHANNEL(2, 1,  0),
    [9]  = DEFINE_DMA_CHANNEL(2, 2,  4),
    [10] = DEFINE_DMA_CHANNEL(2, 3,  8),
    [11] = DEFINE_DMA_CHANNEL(2, 4, 12),
    [12] = DEFINE_DMA_CHANNEL(2, 5, 16),
    [13] = DEFINE_DMA_CHANNEL(2, 6, 20),
    [14] = DEFINE_DMA_CHANNEL(2, 7, 24),
    [15] = DEFINE_DMA_CHANNEL(2, 8, 28),
};

DEFINE_DMA_IRQ_HANDLER(1, 1, 0)
DEFINE_DMA_IRQ_HANDLER(1, 2, 1)
DEFINE_DMA_IRQ_HANDLER(1, 3, 2)
DEFINE_DMA_IRQ_HANDLER(1, 4, 3)
DEFINE_DMA_IRQ_HANDLER(1, 5, 4)
DEFINE_DMA_IRQ_HANDLER(1, 6, 5)
DEFINE_DMA_IRQ_HANDLER(1, 7, 6)
DEFINE_DMA_IRQ_HANDLER(1, 8, 7)

DEFINE_DMA_IRQ_HANDLER(2, 1, 8)
DEFINE_DMA_IRQ_HANDLER(2, 2, 9)
DEFINE_DMA_IRQ_HANDLER(2, 3, 10)
DEFINE_DMA_IRQ_HANDLER(2, 4, 11)
DEFINE_DMA_IRQ_HANDLER(2, 5, 12)
DEFINE_DMA_IRQ_HANDLER(2, 6, 13)
DEFINE_DMA_IRQ_HANDLER(2, 7, 14)
DEFINE_DMA_IRQ_HANDLER(2, 8, 15)

DMA_t dmaGetByTag(dmaTag_t tag)
{
    for (unsigned i = 0; i < ARRAYLEN(dmaDescriptors); i++) {
        if (DMATAG_GET_DMA(dmaDescriptors[i].tag) == DMATAG_GET_DMA(tag) &&
            DMATAG_GET_STREAM(dmaDescriptors[i].tag) == DMATAG_GET_STREAM(tag)) {
            return (DMA_t)&dmaDescriptors[i];
        }
    }
    return (DMA_t)NULL;
}

/* 返回 DMAMUX 请求选择值对应的通道指针；G4 上等价于把 DMA channel 绑定到外设。
 * dmaMuxid 即 DMAMUX request id（见 STM32G4xx HAL DMAMUX 定义）。 */
void dmaMuxEnable(DMA_t dma, uint32_t dmaMuxid)
{
    uint32_t idx = (uint32_t)(dma - (DMA_t)&dmaDescriptors[0]); // 0..15
    // DMAMUX1_Channel0..15 在地址上连续；用基址 + idx 计算，避免宏名差异
    DMAMUX_Channel_TypeDef *mux = (DMAMUX_Channel_TypeDef *)(DMAMUX1_Channel0_BASE
                                    + idx * (DMAMUX1_Channel1_BASE - DMAMUX1_Channel0_BASE));
    dma->dmaMuxref = mux;
    // DMAMUX_CxCR 的 DMAREQ_ID 位：写请求号即完成绑定
    mux->CCR = (mux->CCR & ~DMAMUX_CxCR_DMAREQ_ID) | (dmaMuxid & DMAMUX_CxCR_DMAREQ_ID);
}

void dmaEnableClock(DMA_t dma)
{
    if (dma->dma == DMA1) {
        __HAL_RCC_DMA1_CLK_ENABLE();
        __HAL_RCC_DMAMUX1_CLK_ENABLE();
    } else {
        __HAL_RCC_DMA2_CLK_ENABLE();
        __HAL_RCC_DMAMUX1_CLK_ENABLE();
    }
}

resourceOwner_e dmaGetOwner(DMA_t dma) { return dma->owner; }

void dmaInit(DMA_t dma, resourceOwner_e owner, uint8_t resourceIndex)
{
    dmaEnableClock(dma);
    dma->owner = owner;
    dma->resourceIndex = resourceIndex;
}

void dmaSetHandler(DMA_t dma, dmaCallbackHandlerFuncPtr callback,
                   uint32_t priority, uint32_t userParam)
{
    dmaEnableClock(dma);
    dma->irqHandlerCallback = callback;
    dma->userParam = userParam;
    HAL_NVIC_SetPriority(dma->irqNumber, priority, 0);
    HAL_NVIC_EnableIRQ(dma->irqNumber);
}

void dmaCleanInterrupts(DMA_t dma)
{
    DMA_CLEAR_FLAG(dma, DMA_IT_TCIF | DMA_IT_HTIF | DMA_IT_TEIF);
}

uint32_t dmaGetChannelByTag(dmaTag_t tag)
{
    // G4 上返回 DMAMUX 请求通道索引；调用方主要用 DMA_TAG 定位描述符，
    // 这里给出 channel 序号以兼容通用代码。
    return (DMATAG_GET_DMA(tag) - 1) * 8 + (DMATAG_GET_STREAM(tag) - 1);
}

DMA_t dmaGetByRef(const DMA_Channel_TypeDef * ref)
{
    for (unsigned i = 0; i < ARRAYLEN(dmaDescriptors); i++) {
        if (ref == dmaDescriptors[i].ref) {
            return &dmaDescriptors[i];
        }
    }
    return NULL;
}
