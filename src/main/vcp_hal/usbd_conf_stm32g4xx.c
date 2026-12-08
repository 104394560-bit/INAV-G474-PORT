/**
  ******************************************************************************
  * @file    vcp_hal/usbd_conf_stm32g4xx.c
  * @brief   INAV 的 USB Device 底层实现 —— STM32G4 (USB FS device / HAL PCD)
  *
  * G4 的 USB 是"USB FS device"IP（与 F0/L4/G0 同族），只能走 HAL 的
  * PCD 驱动；F7 那套 OTG（USB_OTG_FS / HAL_PCDEx_SetRxFiFo）在 G4 上
  * 根本不存在。因此本文件按 ST 的 CDC_Standalone 例程重写，但保留
  * INAV 需要的 USBD_LL_* 接口形状（与 F7 版一一对应）。
  *
 * PMA（Packet Memory Area）分配：G4 共 1024 字节。
 *   与 Betaflight 4.5.1 BETAFPVG473 的实测配置一致：
 *   0x014: EP0 OUT  64B
 *   0x054: EP0 IN   64B
 *   0x094: CDC IN   64B
 *   0x0D4: CDC OUT  64B
 *   0x114: CDC CMD   8B
 *   HAL_PCDEx_PMAConfig() 的地址单位是 PMA 内的 16-bit 字偏移，不是普通
 *   字节地址；不要按“8 端点 BTABLE = 0x40 字节”自行放大到 0x40 起。
  *
  * 基于 STMicroelectronics 的 CDC_Standalone 例程（BSD-3-Clause）改写。
  ******************************************************************************
  */

#include "platform.h"

#include "stm32g4xx_hal.h"
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_cdc.h"
#include "usbd_conf.h"
#include "usbd_cdc_interface.h"

PCD_HandleTypeDef hpcd;

/* ------------------------------------------------------------------------- */
/* PMA 布局                                                                   */
/* ------------------------------------------------------------------------- */
/* 直接采用 Betaflight 4.5.1 在 BETAFPVG473 上实测可用的 PMA 布局，
 * 避免按“8 端点 BTABLE = 0x40”推算出的地址与 HAL 的 PMA 地址单位不一致。 */
#define PMA_EP0_OUT_ADDR    0x14
#define PMA_EP0_IN_ADDR     0x54
#define PMA_CDC_IN_ADDR     0x94
#define PMA_CDC_OUT_ADDR    0xD4
#define PMA_CDC_CMD_ADDR    0x114

/* G4 的 stm32g4xx_hal_gpio_ex.h 里漏掉了 USB 的 AF 宏（ST 已知问题），
 * 只定义了其他外设的 AF10。USB FS 在 PA11/PA12 上是 AF10（RM0440 表 12）。 */
#ifndef GPIO_AF10_USB
#define GPIO_AF10_USB       ((uint8_t)0x0A)
#endif

/* ------------------------------------------------------------------------- */
/* PCD BSP                                                                   */
/* ------------------------------------------------------------------------- */

void HAL_PCD_MspInit(PCD_HandleTypeDef *hpcd)
{
    if (hpcd->Instance != USB) {
        return;
    }

    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* PA11 = DM, PA12 = DP */
    GPIO_InitStruct.Pin       = GPIO_PIN_11 | GPIO_PIN_12;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull      = GPIO_NOPULL;
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF10_USB;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    __HAL_RCC_USB_CLK_ENABLE();

    HAL_NVIC_SetPriority(USB_LP_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(USB_LP_IRQn);
}

void HAL_PCD_MspDeInit(PCD_HandleTypeDef *hpcd)
{
    if (hpcd->Instance != USB) {
        return;
    }

    __HAL_RCC_USB_CLK_DISABLE();
    HAL_NVIC_DisableIRQ(USB_LP_IRQn);
}

void USB_LP_IRQHandler(void)
{
    HAL_PCD_IRQHandler(&hpcd);
}

/* ------------------------------------------------------------------------- */
/* PCD -> USB Device Library 回调                                             */
/* ------------------------------------------------------------------------- */

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_SetupStage(hpcd->pData, (uint8_t *)hpcd->Setup);
}

void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_DataOutStage(hpcd->pData, epnum, hpcd->OUT_ep[epnum].xfer_buff);
}

void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_DataInStage(hpcd->pData, epnum, hpcd->IN_ep[epnum].xfer_buff);
}

void HAL_PCD_SOFCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_SOF(hpcd->pData);
}

void HAL_PCD_ResetCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_SetSpeed(hpcd->pData, USBD_SPEED_FULL);
    USBD_LL_Reset(hpcd->pData);
}

void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_Suspend(hpcd->pData);
}

void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_Resume(hpcd->pData);
}

void HAL_PCD_ISOOUTIncompleteCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_IsoOUTIncomplete(hpcd->pData, epnum);
}

void HAL_PCD_ISOINIncompleteCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    USBD_LL_IsoINIncomplete(hpcd->pData, epnum);
}

void HAL_PCD_ConnectCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_DevConnected(hpcd->pData);
}

void HAL_PCD_DisconnectCallback(PCD_HandleTypeDef *hpcd)
{
    USBD_LL_DevDisconnected(hpcd->pData);
}

/* ------------------------------------------------------------------------- */
/* USB Device Library -> PCD 接口                                             */
/* ------------------------------------------------------------------------- */

USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *pdev)
{
    hpcd.Instance                 = USB;
    hpcd.Init.dev_endpoints       = 8;
    hpcd.Init.speed               = PCD_SPEED_FULL;
    hpcd.Init.phy_itface          = PCD_PHY_EMBEDDED;
    hpcd.Init.Sof_enable          = DISABLE;
    hpcd.Init.low_power_enable    = DISABLE;
    hpcd.Init.lpm_enable          = DISABLE;
    hpcd.Init.battery_charging_enable = DISABLE;

    hpcd.pData  = pdev;
    pdev->pData = &hpcd;

    if (HAL_PCD_Init(&hpcd) != HAL_OK) {
        return USBD_FAIL;
    }

    /* 静态 PMA 分配（G4 没有 FIFO 共享，必须逐端点指定） */
    HAL_PCDEx_PMAConfig(&hpcd, 0x00,        PCD_SNG_BUF, PMA_EP0_OUT_ADDR);
    HAL_PCDEx_PMAConfig(&hpcd, 0x80,        PCD_SNG_BUF, PMA_EP0_IN_ADDR);
    HAL_PCDEx_PMAConfig(&hpcd, CDC_IN_EP,   PCD_SNG_BUF, PMA_CDC_IN_ADDR);
    HAL_PCDEx_PMAConfig(&hpcd, CDC_OUT_EP,  PCD_SNG_BUF, PMA_CDC_OUT_ADDR);
    HAL_PCDEx_PMAConfig(&hpcd, CDC_CMD_EP,  PCD_SNG_BUF, PMA_CDC_CMD_ADDR);

    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_DeInit(USBD_HandleTypeDef *pdev)
{
    HAL_PCD_DeInit(pdev->pData);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_Start(USBD_HandleTypeDef *pdev)
{
    HAL_PCD_Start(pdev->pData);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_Stop(USBD_HandleTypeDef *pdev)
{
    HAL_PCD_Stop(pdev->pData);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr, uint8_t ep_type, uint16_t ep_mps)
{
    HAL_PCD_EP_Open(pdev->pData, ep_addr, ep_mps, ep_type);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr)
{
    HAL_PCD_EP_Close(pdev->pData, ep_addr);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_FlushEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr)
{
    HAL_PCD_EP_Flush(pdev->pData, ep_addr);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_StallEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr)
{
    HAL_PCD_EP_SetStall(pdev->pData, ep_addr);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_ClearStallEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr)
{
    HAL_PCD_EP_ClrStall(pdev->pData, ep_addr);
    return USBD_OK;
}

uint8_t USBD_LL_IsStallEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr)
{
    PCD_HandleTypeDef *hpcd = pdev->pData;

    if ((ep_addr & 0x80) == 0x80) {
        return hpcd->IN_ep[ep_addr & 0x7F].is_stall;
    } else {
        return hpcd->OUT_ep[ep_addr & 0x7F].is_stall;
    }
}

USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *pdev, uint8_t dev_addr)
{
    HAL_PCD_SetAddress(pdev->pData, dev_addr);
    return USBD_OK;
}

/* INAV 9.1.0 配套的 STM32_USB_Device_Library 把这两个回调的长度参数
 * 声明为 uint16_t（10.x 为 uint32_t）。9.1.0 下用 uint32_t 会与
 * usbd_core.h 的声明冲突（run#16）；HAL_PCD 接口仍接受 uint32_t，
 * 这里做隐式提升即可。 */
USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *pdev, uint8_t ep_addr, uint8_t *pbuf, uint16_t size)
{
    pdev->ep_in[ep_addr & 0x7F].total_length = size;
    HAL_PCD_EP_Transmit(pdev->pData, ep_addr, pbuf, size);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *pdev, uint8_t ep_addr, uint8_t *pbuf, uint16_t size)
{
    HAL_PCD_EP_Receive(pdev->pData, ep_addr, pbuf, size);
    return USBD_OK;
}

uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *pdev, uint8_t ep_addr)
{
    return HAL_PCD_EP_GetRxCount(pdev->pData, ep_addr);
}

void USBD_LL_Delay(uint32_t Delay)
{
    HAL_Delay(Delay);
}
