/*
 * This file is part of Cleanflight / INAV Project.
 *
 * G4 PORT: 本文件基于 INAV maintenance-10.x src/main/drivers/dma.h，
 * 保留全部原有 MCU 分支，新增 STM32G4 分支（channel + DMAMUX）。
 * 由 build_all.sh 覆盖到 INAV 源码树。CI 只编译 G4 target，覆盖安全。
 *
 * License: MPL 2.0 / GPLv3 (同上游)
 */
#pragma once

#include "resource.h"

struct dmaChannelDescriptor_s;

typedef uint32_t dmaTag_t;
typedef struct dmaChannelDescriptor_s * DMA_t;

#if defined(UNIT_TEST)
typedef uint32_t DMA_TypeDef;
#endif

#define DMA_TAG(dma, stream, channel)   ( (((dma) & 0x03) << 12) | (((stream) & 0x0F) << 8) | (((channel) & 0xFF) << 0) )
#define DMA_NONE                        (0)
#define DMATAG_GET_DMA(x)               ( ((x) >> 12) & 0x03 )
#define DMATAG_GET_STREAM(x)            ( ((x) >> 8)  & 0x0F )
#define DMATAG_GET_CHANNEL(x)           ( ((x) >> 0)  & 0xFF )

typedef void (*dmaCallbackHandlerFuncPtr)(DMA_t channelDescriptor);

/* ======================================================================== */
/* DMA channel descriptor —— 按 MCU 系列分派                                  */
/* ======================================================================== */
#if defined(STM32G4)
    /* STM32G4: DMA channel + DMAMUX。类型使用 ST CMSIS 命名。
     * flagsShift = (channel-1)*4，对应 ISR/IFCR 里每通道 4 bit 的标志位。 */
    #define DMA_IT_TCIF   DMA_ISR_TCIF1
    #define DMA_IT_HTIF   DMA_ISR_HTIF1
    #define DMA_IT_TEIF   DMA_ISR_TEIF1

    typedef struct dmaChannelDescriptor_s {
        dmaTag_t                    tag;
        DMA_TypeDef*                dma;
        DMA_Channel_TypeDef*        ref;
        DMAMUX_Channel_TypeDef*     dmaMuxref;
        dmaCallbackHandlerFuncPtr   irqHandlerCallback;
        uint32_t                    flagsShift;
        IRQn_Type                   irqNumber;
        uint32_t                    userParam;
        resourceOwner_e             owner;
        uint8_t                     resourceIndex;
    } dmaChannelDescriptor_t;

#elif defined(AT32F43x)
    #define DMA_IT_TCIF   ((uint32_t)0x00000002)
    #define DMA_IT_HTIF   ((uint32_t)0x00000004)
    #define DMA_IT_DMEIF  ((uint32_t)0x00000008)

    typedef struct dmaChannelDescriptor_s {
        dmaTag_t                    tag;
        dma_type*                   dma;
        dma_channel_type*           ref;
        dmaCallbackHandlerFuncPtr   irqHandlerCallback;
        uint32_t                    flagsShift;
        IRQn_Type                   irqNumber;
        uint32_t                    userParam;
        resourceOwner_e             owner;
        uint8_t                     resourceIndex;
        dmamux_channel_type*        dmaMuxref;
    } dmaChannelDescriptor_t;

#else
    #define DMA_IT_TCIF   ((uint32_t)0x00000020)
    #define DMA_IT_HTIF   ((uint32_t)0x00000010)
    #define DMA_IT_TEIF   ((uint32_t)0x00000008)
    #define DMA_IT_DMEIF  ((uint32_t)0x00000004)
    #define DMA_IT_FEIF   ((uint32_t)0x00000001)

    typedef struct dmaChannelDescriptor_s {
        dmaTag_t                    tag;
        DMA_TypeDef*                dma;
    #if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)
        DMA_Stream_TypeDef*         ref;
    #else
        DMA_Channel_TypeDef*        ref;
    #endif
        dmaCallbackHandlerFuncPtr   irqHandlerCallback;
        uint32_t                    flagsShift;
        IRQn_Type                   irqNumber;
        uint32_t                    userParam;
        resourceOwner_e             owner;
        uint8_t                     resourceIndex;
    } dmaChannelDescriptor_t;
#endif

/* ======================================================================== */
/* DMA 描述符 / IRQ / FLAG 宏                                                 */
/* ======================================================================== */
#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)
    #define DEFINE_DMA_CHANNEL(d, s, f) { \
            .tag = DMA_TAG(d, s, 0), .dma = DMA##d, .ref = DMA##d##_Stream##s, \
            .irqHandlerCallback = NULL, .flagsShift = f, \
            .irqNumber = DMA##d##_Stream##s##_IRQn, .userParam = 0 }
    #define DEFINE_DMA_IRQ_HANDLER(d, s, i) void DMA##d##_Stream##s##_IRQHandler(void) {\
            if (dmaDescriptors[i].irqHandlerCallback) \
                dmaDescriptors[i].irqHandlerCallback(&dmaDescriptors[i]); }
    #define DMA_CLEAR_FLAG(d, flag) if ((d)->flagsShift > 31) (d)->dma->HIFCR = ((flag) << ((d)->flagsShift - 32)); else (d)->dma->LIFCR = ((flag) << (d)->flagsShift)
    #define DMA_GET_FLAG_STATUS(d, flag) ((d)->flagsShift > 31 ? (d)->dma->HISR & ((flag) << ((d)->flagsShift - 32)) : (d)->dma->LISR & ((flag) << (d)->flagsShift))
    DMA_t dmaGetByRef(const DMA_Stream_TypeDef * ref);

#elif defined(STM32G4)
    /* G4: DMAMUX 的请求源由外设决定，必须运行时分配，编译期无法定死。
     * 因此 dmaMuxref 在 DEFINE_DMA_CHANNEL 里置 NULL，由 dma_stm32g4xx.c 的
     * dmaMuxEnable() 依据 DMA 描述符计算 DMAMUX1_ChannelN 并写入 DMAMUX CCR。 */
    #define DEFINE_DMA_CHANNEL(d, s, f) { \
            .tag = DMA_TAG(d, s, 0), .dma = DMA##d, .ref = DMA##d##_Channel##s, \
            .dmaMuxref = NULL, \
            .irqHandlerCallback = NULL, .flagsShift = f, \
            .irqNumber = DMA##d##_Channel##s##_IRQn, .userParam = 0 }
    #define DEFINE_DMA_IRQ_HANDLER(d, s, i) void DMA##d##_Channel##s##_IRQHandler(void) {\
            dmaDescriptors[i].dma->IFCR = (0x3F << dmaDescriptors[i].flagsShift); \
            if (dmaDescriptors[i].irqHandlerCallback) \
                dmaDescriptors[i].irqHandlerCallback(&dmaDescriptors[i]); }
    #define DMA_CLEAR_FLAG(d, flag) ((d)->dma->IFCR = ((flag) << (d)->flagsShift))
    #define DMA_GET_FLAG_STATUS(d, flag) ((d)->dma->ISR & ((flag) << (d)->flagsShift))
    DMA_t dmaGetByRef(const DMA_Channel_TypeDef * ref);
    void dmaMuxEnable(DMA_t dma, uint32_t dmaMuxid);

    /* --- LL 兼容层 ---------------------------------------------------------
     * G4 只有 channel，没有 stream。INAV 的通用文件（timer_impl_hal.c）用的是
     * F4/F7 的 stream 风格 LL 调用，这里把同名/同参的接口映射过去，
     * 避免为了编过而大改上游文件。
     * LL_DMA_CHANNEL_x 的数值就是 1..7，正好对上 DMA_TAG 里的 stream 字段。 */
    #define LL_DMA_STREAM_0                 LL_DMA_CHANNEL_1
    #define LL_DMA_STREAM_1                 LL_DMA_CHANNEL_1
    #define LL_DMA_STREAM_2                 LL_DMA_CHANNEL_2
    #define LL_DMA_STREAM_3                 LL_DMA_CHANNEL_3
    #define LL_DMA_STREAM_4                 LL_DMA_CHANNEL_4
    #define LL_DMA_STREAM_5                 LL_DMA_CHANNEL_5
    #define LL_DMA_STREAM_6                 LL_DMA_CHANNEL_6
    #define LL_DMA_STREAM_7                 LL_DMA_CHANNEL_7

    #define LL_DMA_DisableStream            LL_DMA_DisableChannel
    #define LL_DMA_EnableStream             LL_DMA_EnableChannel
    #define LL_DMA_IsEnabledStream          LL_DMA_IsEnabledChannel

#elif defined(AT32F43x)
    #define DEFINE_DMA_CHANNEL(d, s, f) { \
            .tag = DMA_TAG(d, s, 0), .dma = DMA##d, .ref = DMA##d##_CHANNEL##s, \
            .irqHandlerCallback = NULL, .flagsShift = f, \
            .irqNumber = DMA##d##_Channel##s##_IRQn, .userParam = 0, \
            .dmaMuxref = (dmamux_channel_type *)DMA##d##MUX_CHANNEL##s }
    #define DEFINE_DMA_IRQ_HANDLER(d, s, i) void DMA##d##_Channel##s##_IRQHandler(void) {\
            if (dmaDescriptors[i].irqHandlerCallback) \
                dmaDescriptors[i].irqHandlerCallback(&dmaDescriptors[i]); }
    #define DMA_CLEAR_FLAG(d, flag) (d)->dma->clr = ((flag) << (d)->flagsShift)
    #define DMA_GET_FLAG_STATUS(d, flag) ((d)->dma->sts & ((flag) << (d)->flagsShift))
    DMA_t dmaGetByRef(const dma_channel_type * ref);
    void dmaMuxEnable(DMA_t dma, uint32_t dmaMuxid);
#endif

/* ======================================================================== */
/* 通用 API（所有系列共用）                                                    */
/* ======================================================================== */
DMA_t dmaGetByTag(dmaTag_t tag);
uint32_t dmaGetChannelByTag(dmaTag_t tag);
resourceOwner_e dmaGetOwner(DMA_t dma);
void dmaInit(DMA_t dma, resourceOwner_e owner, uint8_t resourceIndex);
void dmaEnableClock(DMA_t dma);
void dmaSetHandler(DMA_t dma, dmaCallbackHandlerFuncPtr callback, uint32_t priority, uint32_t userParam);
void dmaCleanInterrupts(DMA_t dma);
