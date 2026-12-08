# =============================================================================
# STM32G4 MCU 系列支持 —— INAV 10.x
#
# 设计依据：
#   * INAV 的 F7 / H7 系列本来就走 HAL/LL 驱动，G4 同属 HAL 阵营，
#     因此本文件以 cmake/stm32f7.cmake 为骨架，而非 F4（SPL）。
#   * HAL/LL 源码清单对照 Betaflight src/platform/STM32/mk/STM32G4.mk。
#   * G4 的 DMA 是 "channel + DMAMUX" 架构，与 INAV 已有的 AT32F43x 分支
#     同构（见 drivers/dma_at32f43x.c），故 dma_stm32g4xx.c 按该模型实现。
#
# 首次编译预期：本文件只负责"把源码挂进构建"，能否通过取决于 src/main/ 下
# 各 *_stm32g4xx.c 胶水层与 INAV 通用 HAL 层的接口对齐，需按 build.log 迭代。
# 为降低首轮失败面，暂不启用 BOOTLOADER / SVD（二者需要额外的链接脚本与
# svd 文件），待基础固件编译通过后再补。
# =============================================================================
include(cortex-m4f)
include(stm32g4-usb)

set(STM32G4_HAL_DIR "${MAIN_LIB_DIR}/main/STM32G4/Drivers/STM32G4xx_HAL_Driver")

# 仅列出 INAV 实际会用到的 HAL/LL 源；去掉 G4 特有的 cordic/fmac，
# 避免引入 *_REGISTER_CALLBACKS 之类的额外配置依赖。
set(STM32G4_HAL_SRC
    stm32g4xx_hal.c
    stm32g4xx_hal_adc.c
    stm32g4xx_hal_adc_ex.c
    stm32g4xx_hal_cortex.c
    stm32g4xx_hal_dma.c
    stm32g4xx_hal_dma_ex.c
    stm32g4xx_hal_exti.c
    stm32g4xx_hal_flash.c
    stm32g4xx_hal_flash_ex.c
    stm32g4xx_hal_gpio.c
    stm32g4xx_hal_i2c.c
    stm32g4xx_hal_i2c_ex.c
    stm32g4xx_hal_pcd.c
    stm32g4xx_hal_pcd_ex.c
    stm32g4xx_hal_pwr.c
    stm32g4xx_hal_pwr_ex.c
    stm32g4xx_hal_rcc.c
    stm32g4xx_hal_rcc_ex.c
    stm32g4xx_hal_rtc.c
    stm32g4xx_hal_rtc_ex.c
    stm32g4xx_hal_spi.c
    stm32g4xx_hal_spi_ex.c
    stm32g4xx_hal_tim.c
    stm32g4xx_hal_tim_ex.c
    stm32g4xx_hal_uart.c
    stm32g4xx_hal_uart_ex.c
    stm32g4xx_hal_usart.c
    stm32g4xx_ll_adc.c
    stm32g4xx_ll_dma.c
    stm32g4xx_ll_exti.c
    stm32g4xx_ll_gpio.c
    stm32g4xx_ll_rcc.c
    stm32g4xx_ll_spi.c
    stm32g4xx_ll_tim.c
    stm32g4xx_ll_usart.c
    stm32g4xx_ll_usb.c
    stm32g4xx_ll_utils.c
)
list(TRANSFORM STM32G4_HAL_SRC PREPEND "${STM32G4_HAL_DIR}/Src/")

set(STM32G4_CMSIS_DEVICE_DIR "${MAIN_LIB_DIR}/main/STM32G4/Drivers/CMSIS/Device/ST/STM32G4xx")

set(STM32G4_VCP_DIR "${MAIN_SRC_DIR}/vcp_hal")
set(STM32G4_VCP_SRC
    usbd_desc.c
    usbd_conf_stm32g4xx.c
    usbd_cdc_interface.c
)
list(TRANSFORM STM32G4_VCP_SRC PREPEND "${STM32G4_VCP_DIR}/")

set(STM32G4_INCLUDE_DIRS
    ${STM32G4_HAL_DIR}/Inc
    ${STM32G4_CMSIS_DEVICE_DIR}/Include
)

# MCU 特化驱动（本移植新增）+ INAV 已有通用 HAL 驱动（直接复用）。
main_sources(STM32G4_SRC
    target/system_stm32g4xx.c          # 时钟树：HSI16 -> PLL -> 168MHz
    config/config_streamer_stm32g4.c   # 内部 Flash 配置写入（G4 双 Bank / 2KB 页）
    config/config_streamer_ram.c
    config/config_streamer_extflash.c
    drivers/adc_stm32g4xx.c
    drivers/bus_i2c_hal.c
    drivers/dma_stm32g4xx.c            # DMAMUX 版 DMA
    drivers/bus_spi_hal_ll.c
    drivers/timer.c
    drivers/timer_impl_hal.c
    drivers/timer_stm32g4xx.c
    drivers/system_stm32g4xx.c
    drivers/serial_uart_stm32g4xx.c
    drivers/serial_uart_hal.c
)

set(STM32G4_DEFINITIONS
    ${CORTEX_M4F_DEFINITIONS}
    USE_HAL_DRIVER
    USE_FULL_LL_DRIVER
    STM32G4
)

# 只挂"与具体 target 无关"的固定参数；NAME / 变体宏 / 链接脚本等由调用方经
# ${ARGN} 传入，避免 COMPILE_DEFINITIONS 关键字重复。
function(target_stm32g4xx)
    target_stm32(
        SOURCES ${STM32G4_HAL_SRC} ${STM32G4_SRC}
        COMPILE_OPTIONS ${CORTEX_M4F_COMMON_OPTIONS} ${CORTEX_M4F_COMPILE_OPTIONS}
        # INAV 9.1.0 的 target_stm32() 只识别 INCLUDE_DIRECTORIES，
        # 不识别 10.x 才有的 SYSTEM_INCLUDE_DIRECTORIES；后者会让 settings.rb
        # 生成器探测头文件时丢掉 G4 CMSIS include 路径（run#15）。
        # 改用普通 -I 同时兼容 9.1.0 与 10.x。
        INCLUDE_DIRECTORIES ${STM32G4_INCLUDE_DIRS}
        LINK_OPTIONS ${CORTEX_M4F_COMMON_OPTIONS} ${CORTEX_M4F_LINK_OPTIONS}
        # 不启用 USB 大容量存储（MSC）：本板没有 SD 卡，VCP 只做 CDC 设备。
        # INAV 只要 target.h 里有 USE_FLASHFS/USE_SDCARD 就会自动加 MSC 与
        # USE_USB_MSC，而 MSC 需要额外的 PMA 端点与 usb_msc_f7xx.c（OTG 专用），
        # 所以这里显式 DISABLE_MSC。黑匣子写 SPI Flash 不受影响。
        DISABLE_MSC
        VCP_SOURCES ${STM32G4_USB_SRC} ${STM32G4_VCP_SRC}
        VCP_INCLUDE_DIRECTORIES ${STM32G4_USB_INCLUDE_DIRS} ${STM32G4_VCP_DIR}
        OPENOCD_TARGET stm32g4x
        ${ARGN}
    )
endfunction()

# STM32G474CEU6: 512KB Flash / 128KB SRAM，无外部晶振（HSE=0，用 HSI）。
#
# 优化等级用 -Os 而不是 -O2：run#13 用 -O2 链接时 .text 需要 563840 字节，
# 而 512KB 里除去向量表/config 只剩 488K，超出 64128 字节。G4 的 HAL 本身
# 比 F4/F7 的更胖，再叠加 INAV 导航栈（定点/定高/返航 + GPS + MAG + BARO +
# MSP DisplayPort），-Os 是能塞进 512KB 的现实选择。INAV 官方对 512KB 目标
# 也是用 -Os。
#
# 参数：
#   name          固件 target 名
#   variant_def   接收机变体编译宏（G4_RX_VARIANT_CRSF / G4_RX_VARIANT_SBUS）
function(target_stm32g474ce name variant_def)
    target_stm32g4xx(
        NAME ${name}
        STARTUP startup_stm32g474xx.s
        COMPILE_DEFINITIONS
            ${STM32G4_DEFINITIONS}
            STM32G474xx
            MCU_FLASH_SIZE=512
            # 不要在这里定义 HSE_VALUE：INAV 全局已由 STM32_DEFAULT_HSE_MHZ
            # 注入 -DHSE_VALUE=8000000，重复定义会产生 "HSE_VALUE redefined"
            # warning（run#5）。本板实际无外部晶振，时钟树走 HSI（见
            # system_stm32g4xx.c），不依赖 HSE_VALUE 的数值。
            ${variant_def}
        LINKER_SCRIPT stm32_flash_g474
        OPTIMIZATION -Os
        ${ARGN}
    )
endfunction()
