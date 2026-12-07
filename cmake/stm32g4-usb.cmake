# =============================================================================
# STM32G4 USB Device (VCP / MSC) —— 供 cmake/stm32g4.cmake 使用
#
# ST 的 HAL 版 USB Device Library 的 Core / CDC / MSC 层与具体 MCU 无关，
# 只有 usbd_conf_*.c 与 PCD 底层相关。build_all.sh 会把 INAV 自带的 F7
# Middlewares 复制到 G4 库树下，因此这里直接指向那份通用源码。
#
# 变量命名与 cmake/stm32f7-usb.cmake 保持一致，便于对照：
#   STM32G4_USB_SRC       —— Core + CDC + HID + MSC 源文件
#   STM32G4_USBMSC_SRC    —— MSC 追加源（target_stm32 的 MSC_SOURCES）
#   STM32G4_USB_INCLUDE_DIRS
# =============================================================================
set(STM32G4_USBCORE_DIR "${MAIN_LIB_DIR}/main/STM32G4/Middlewares/ST/STM32_USB_Device_Library/Core")
set(STM32G4_USBCDC_DIR  "${MAIN_LIB_DIR}/main/STM32G4/Middlewares/ST/STM32_USB_Device_Library/Class/CDC")
set(STM32G4_USBHID_DIR  "${MAIN_LIB_DIR}/main/STM32G4/Middlewares/ST/STM32_USB_Device_Library/Class/HID")
set(STM32G4_USBMSC_DIR  "${MAIN_LIB_DIR}/main/STM32G4/Middlewares/ST/STM32_USB_Device_Library/Class/MSC")

set(STM32G4_USBCORE_SRC usbd_core.c usbd_ctlreq.c usbd_ioreq.c)
list(TRANSFORM STM32G4_USBCORE_SRC PREPEND "${STM32G4_USBCORE_DIR}/Src/")

set(STM32G4_USBCDC_SRC usbd_cdc.c)
list(TRANSFORM STM32G4_USBCDC_SRC PREPEND "${STM32G4_USBCDC_DIR}/Src/")

set(STM32G4_USBHID_SRC usbd_hid.c)
list(TRANSFORM STM32G4_USBHID_SRC PREPEND "${STM32G4_USBHID_DIR}/Src/")

set(STM32G4_USBMSC_SRC usbd_msc.c usbd_msc_bot.c usbd_msc_data.c usbd_msc_scsi.c)
list(TRANSFORM STM32G4_USBMSC_SRC PREPEND "${STM32G4_USBMSC_DIR}/Src/")

set(STM32G4_USB_INCLUDE_DIRS
    "${STM32G4_USBCORE_DIR}/Inc"
    "${STM32G4_USBCDC_DIR}/Inc"
    "${STM32G4_USBHID_DIR}/Inc"
    "${STM32G4_USBMSC_DIR}/Inc"
)

# VCP 只需要 Core + CDC；MSC 由 target_stm32 的 MSC_SOURCES 单独追加。
# 注意：不要在这里把 MSC 编进 VCP，否则会与 MSC target 重复定义符号。
set(STM32G4_USB_SRC
    ${STM32G4_USBCORE_SRC}
    ${STM32G4_USBCDC_SRC}
    ${STM32G4_USBHID_SRC}
    ${STM32G4_USBMSC_SRC}
)
