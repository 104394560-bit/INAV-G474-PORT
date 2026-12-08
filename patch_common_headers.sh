#!/usr/bin/env bash
# =============================================================================
# 给 INAV 的通用头文件补 STM32G4 支持。
#
# 策略（刻意保守，避免改坏 INAV 上游文件）：
#   * drivers/dma.h       —— 由 port/src/main/drivers/dma.h 提供 G4 专用完整版，
#                            build_all.sh 会整体覆盖（CI 只编 G4 target，安全）。
#   * drivers/timer.h     —— 加 G4 的 timCCR_t 类型 与 HARDWARE_TIMER_DEFINITION_COUNT
#                            / TIMER_INDEX（G4: TIM1-8, 15-17, 20 共 12 个）。
#   * drivers/timer_def.h —— 加 #elif defined(STM32G4) 引入 timer_def_stm32g4xx.h。
#   * drivers/io.h        —— IOCFG_* 复用 F7/H7 分支（G4 的 GPIO 枚举与 F7 相同）。
#   * drivers/rcc.h       —— RCC_AHB2 等宏对 G4 也成立（ADC 在 AHB2）。
#   * platform.h          —— 插入 CMSIS 头。
#   * config/config_streamer.h —— G4 buffer 改 8 字节（只能 64-bit 双字编程）。
#
# 全部幂等；找不到锚点只 WARN 不改。实际改动记录到 port/HEADER_PATCHES.md。
# =============================================================================
set -euo pipefail

INAV=""; PORT=""
while [ $# -gt 0 ]; do
    case "$1" in
        --inav) INAV="$2"; shift 2;;
        --port) PORT="$2"; shift 2;;
        *) echo "未知参数: $1" >&2; exit 1;;
    esac
done
[ -n "$INAV" ] && [ -n "$PORT" ] || { echo "用法: patch_common_headers.sh --inav <dir> --port <dir>" >&2; exit 1; }
command -v python3 >/dev/null 2>&1 || { echo "需要 python3" >&2; exit 1; }

python3 - "$INAV" "$PORT" <<'PYEOF'
import os
import sys

inav, port = sys.argv[1], sys.argv[2]
src = os.path.join(inav, "src", "main")
notes = []


def log(s):
    print(s)
    notes.append(s)


def read(p):
    return open(p, encoding="utf-8", errors="surrogateescape").read()


def write(p, t):
    open(p, "w", encoding="utf-8", errors="surrogateescape").write(t)


def patch_replace(rel, old, new, desc):
    """把 old 精确替换为 new（只替换第一次）。已含 new 则跳过。"""
    p = os.path.join(src, rel)
    if not os.path.isfile(p):
        log("[WARN] 未找到 %s" % rel)
        return
    t = read(p)
    if new in t:
        log("[skip] %s 已含目标改动（%s）" % (rel, desc))
        return
    if old not in t:
        log("[WARN] %s 未找到锚点，跳过: %s" % (rel, desc))
        return
    write(p, t.replace(old, new, 1))
    log("[patch] %s: %s" % (rel, desc))


def patch_before(rel, anchor, block, desc):
    """在 anchor 之前插入 block（只插一次）。"""
    p = os.path.join(src, rel)
    if not os.path.isfile(p):
        log("[WARN] 未找到 %s" % rel)
        return
    t = read(p)
    marker = block.split("\n")[0].strip()
    if marker and marker in t:
        log("[skip] %s 已含 %s" % (rel, desc))
        return
    if anchor not in t:
        log("[WARN] %s 未找到锚点，跳过: %s" % (rel, desc))
        return
    write(p, t.replace(anchor, block + anchor, 1))
    log("[patch] %s: %s" % (rel, desc))


# ----------------------------------------------------------- platform.h -----
# G4 的 CMSIS 设备头（放在 F7 分支之前，保持与其它系列的并列关系）
# U_ID_0/1/2：INAV 的 fc_msp.c / usbd_desc.c 用这三个宏读 96bit 唯一 ID。
# F4/F7 的 CMSIS 头里没有，是 INAV 自己在 platform.h 里按 MCU 定义的；
# G4 的 UID 基址是 0x1FFF7590（RM0440 §3.3.1，96bit）。
patch_before(
    "platform.h",
    "#elif defined(STM32F7)\n",
    "// --- STM32G4 series (added by G4 port) ---\n"
    "#elif defined(STM32G4)\n"
    "#include \"stm32g4xx.h\"\n"
    "#include \"system_stm32g4xx.h\"\n"
    "\n"
    "/* 96-bit unique device ID (RM0440 3.3.1) */\n"
    "#define U_ID_0  (*(uint32_t *)0x1FFF7590)\n"
    "#define U_ID_1  (*(uint32_t *)0x1FFF7594)\n"
    "#define U_ID_2  (*(uint32_t *)0x1FFF7598)\n\n",
    "STM32G4 CMSIS 头 + U_ID",
)

# ------------------------------------------------------ config_streamer.h ----
# G4 只能 64-bit 双字编程，buffer 必须是 8 字节（默认走 4）。
# 不注入的话 impl_write_word 拿到的 buffer 只有 4 字节有效数据。
patch_before(
    "config/config_streamer.h",
    "#elif defined(STM32H7)\n",
    "#elif defined(STM32G4)\n"
    "/* G4 only supports 64-bit double-word programming */\n"
    "#define CONFIG_STREAMER_BUFFER_SIZE 8\n",
    "CONFIG_STREAMER_BUFFER_SIZE=8",
)

# --------------------------------------------------------------- io.h -------
# G4 的 HAL GPIO 枚举（GPIO_MODE_AF_PP / GPIO_SPEED_FREQ_LOW / GPIO_NOPULL ...）
# 与 F7/H7 完全一致，直接并入该分支，不必新写一套 IOCFG_*。
patch_replace(
    "drivers/io.h",
    "#if defined(STM32F7) || defined(STM32H7)",
    "#if defined(STM32F7) || defined(STM32H7) || defined(STM32G4)",
    "IOCFG_* 复用 F7/H7 分支",
)

# ------------------------------------------------------------ timer.h -------
# G4 的 TIM 寄存器宽度与 F7 相同（CCR/CCER/SR/CNT 都是 32 位访问）
patch_replace(
    "drivers/timer.h",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)|| defined(AT32F43x)",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7) || defined(STM32G4) || defined(AT32F43x)",
    "timCCR_t / timCCER_t / timSR_t / timCNT_t",
)

# G4 定时器：TIM1..TIM8 + TIM15/16/17 + TIM20，共 12 个，索引不是 n-1
patch_before(
    "drivers/timer.h",
    "#elif defined(STM32H7)\n#define HARDWARE_TIMER_DEFINITION_COUNT 14",
    "#elif defined(STM32G4)\n"
    "/* G4: TIM1..TIM8, TIM15..TIM17, TIM20 — 12 timers, packed table */\n"
    "#define HARDWARE_TIMER_DEFINITION_COUNT 12\n"
    "#define TIMER_INDEX(n)                  ((n) <= 8 ? (n) - 1 : ((n) == 20 ? 11 : (n) - 7))\n",
    "HARDWARE_TIMER_DEFINITION_COUNT / TIMER_INDEX",
)

# --------------------------------------------------------- timer_def.h ------
patch_before(
    "drivers/timer_def.h",
    "#elif defined(STM32H7)\n    #include \"timer_def_stm32h7xx.h\"",
    "#elif defined(STM32G4)\n    #include \"timer_def_stm32g4xx.h\"\n",
    "引入 timer_def_stm32g4xx.h",
)

# --------------------------------------------------------------- rcc.h ------
# G4 的 ADC 时钟在 RCC_AHB2ENR_ADC12EN，需要 RCC_AHB2 宏（原只在 H7 定义）
patch_replace(
    "drivers/rcc.h",
    "#ifdef STM32H7",
    "#if defined(STM32H7) || defined(STM32G4)",
    "RCC_AHB2/AHB3/AHB4/APB1L/APB1H/APB3/APB4 宏",
)

# G4 的 APB1 时钟使能寄存器拆成 APB1ENR1/APB1ENR2，宏名必须换成 ENR1_；
# 另外 G474 没有 TIM9..TIM14 和 ADC1(APB2 版)，给这些死条目 0 掩码。
patch_before(
    "drivers/rcc.h",
    "void RCC_ClockCmd(rccPeriphTag_t periphTag, FunctionalState NewState);",
    "#if defined(STM32G4)\n"
    "/* G4: APB1 外设时钟在 RCC_APB1ENR1（APB1ENR2 上的外设 INAV 不用） */\n"
    "#undef RCC_APB1\n"
    "#define RCC_APB1(periph) RCC_ENCODE(RCC_APB1, RCC_APB1ENR1_ ## periph ## EN)\n"
    "/* G474 不存在的定时器（TIM9..TIM14）：rcc 查找表里保留条目但掩码为 0 */\n"
    "#if !defined(RCC_APB2ENR_TIM9EN)\n"
    "#define RCC_APB2ENR_TIM9EN   0u\n"
    "#define RCC_APB2ENR_TIM10EN  0u\n"
    "#define RCC_APB2ENR_TIM11EN  0u\n"
    "#endif\n"
    "#if !defined(RCC_APB1ENR1_TIM12EN)\n"
    "#define RCC_APB1ENR1_TIM12EN 0u\n"
    "#define RCC_APB1ENR1_TIM13EN 0u\n"
    "#define RCC_APB1ENR1_TIM14EN 0u\n"
    "#endif\n"
    "/* INAV 的表里 ADC1 写作 RCC_APB2(ADC1)；G4 的 ADC 实际在 AHB2，\n"
    " * adc_stm32g4xx.c 直接用 RCC_AHB2(ADC12)，这里只需让它能编过。 */\n"
    "#if !defined(RCC_APB2ENR_ADC1EN)\n"
    "#define RCC_APB2ENR_ADC1EN   0u\n"
    "#endif\n"
    "#endif\n\n",
    "G4 APB1ENR1 / 缺失定时器掩码",
)

# --------------------------------------------------------------- io.c -------
# IO_EXTI_Line(): G4 的 EXTI 线同样是 1<<pin，直接并入 F4/F7/H7 分支
patch_replace(
    "drivers/io.c",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7) || defined(AT32F43x)\n"
    "    return 1 << IO_GPIOPinIdx(io);",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7) || defined(STM32G4) || defined(AT32F43x)\n"
    "    return 1 << IO_GPIOPinIdx(io);",
    "IO_EXTI_Line 支持 G4",
)
# ioPortDefs[]：G4 的 GPIO 时钟挂在 **AHB2**（RCC_AHB2ENR_GPIOxEN），
# 不是 F4/F7 的 AHB1。run#12 就是因为我先把 G4 并进 F7 分支，导致
# rcc.h:33 的 RCC_AHB1(GPIOA) 展开成不存在的 RCC_AHB1ENR_GPIOAEN。
# G4 上 AHB1ENR bit0..5 是 DMA1/DMA2/DMAMUX/... 一旦误用会去开 DMA 而不是
# GPIO，所以必须单独一段，而不是简单并入 F7。
patch_replace(
    "drivers/io.c",
    "#elif defined(STM32F7)\n"
    "const struct ioPortDef_s ioPortDefs[] = {",
    "#elif defined(STM32G4)\n"
    "/* G4: GPIO 时钟在 AHB2（RCC_AHB2ENR_GPIOxEN） */\n"
    "const struct ioPortDef_s ioPortDefs[] = {\n"
    "    { RCC_AHB2(GPIOA) },\n"
    "    { RCC_AHB2(GPIOB) },\n"
    "    { RCC_AHB2(GPIOC) },\n"
    "    { RCC_AHB2(GPIOD) },\n"
    "    { RCC_AHB2(GPIOE) },\n"
    "    { RCC_AHB2(GPIOF) },\n"
    "};\n"
    "#elif defined(STM32F7)\n"
    "const struct ioPortDef_s ioPortDefs[] = {",
    "ioPortDefs 表用 AHB2（G4 专属）",
)
# IOConfigGPIO() / IOConfigGPIOAF()：G4 与 F7/H7 一样走 HAL_GPIO_Init
# （GPIO_InitTypeDef 的 Mode/Speed/Pull/Alternate 位域布局相同）。
# run#11 链接期 56 个 undefined reference（IOConfigGPIO 36 次、
# IOConfigGPIOAF 20 次）就是这两段被 F7/H7 的条件编译排除掉了。
patch_replace(
    "drivers/io.c",
    "#if defined(STM32F7) || defined(STM32H7)\n"
    "\n"
    "void IOConfigGPIO(IO_t io, ioConfig_t cfg)",
    "#if defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n"
    "\n"
    "void IOConfigGPIO(IO_t io, ioConfig_t cfg)",
    "IOConfigGPIO/AF 走 HAL 分支",
)

# --------------------------------------------------------------- exti.c -----
# G4 的 EXTI 分组 IRQ 与 F4/F7/H7 完全一致（EXTI0..4 / EXTI9_5 / EXTI15_10）
patch_replace(
    "drivers/exti.c",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)\n"
    "static const uint8_t extiGroupIRQn[EXTI_IRQ_GROUPS] = {",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n"
    "static const uint8_t extiGroupIRQn[EXTI_IRQ_GROUPS] = {",
    "EXTI 分组 IRQ 表",
)
# G4 用 HAL_GPIO_Init 配置中断线（与 F7/H7 同一条路径）
patch_replace(
    "drivers/exti.c",
    "#if defined(STM32F7) || defined(STM32H7)\n"
    "void EXTIConfig(IO_t io, extiCallbackRec_t *cb, int irqPriority, ioConfig_t config)",
    "#if defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n"
    "void EXTIConfig(IO_t io, extiCallbackRec_t *cb, int irqPriority, ioConfig_t config)",
    "EXTIConfig 走 HAL_GPIO_Init 分支",
)
# G4 的 EXTI 寄存器按 bank 分开：IMR1 / PR1
patch_replace(
    "drivers/exti.c",
    "#else\n#define EXTI_REG_IMR (EXTI->IMR)\n#define EXTI_REG_PR  (EXTI->PR)\n#endif",
    "#elif defined(STM32G4)\n"
    "#define EXTI_REG_IMR (EXTI->IMR1)\n"
    "#define EXTI_REG_PR  (EXTI->PR1)\n"
    "#else\n#define EXTI_REG_IMR (EXTI->IMR)\n#define EXTI_REG_PR  (EXTI->PR)\n#endif",
    "EXTI_REG_IMR/PR 用 IMR1/PR1",
)
patch_replace(
    "drivers/exti.c",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)|| defined(AT32F43x)\n"
    "    uint32_t extiLine = IO_EXTI_Line(io);",
    "#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7) || defined(STM32G4) || defined(AT32F43x)\n"
    "    uint32_t extiLine = IO_EXTI_Line(io);",
    "EXTIEnable 支持 G4",
)

# --------------------------------------------------------------- exti.h -----
patch_replace(
    "drivers/exti.h",
    "#if defined(STM32F7) || defined(STM32H7)\n"
    "void EXTIConfig(IO_t io, extiCallbackRec_t *cb, int irqPriority, ioConfig_t config);",
    "#if defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n"
    "void EXTIConfig(IO_t io, extiCallbackRec_t *cb, int irqPriority, ioConfig_t config);",
    "EXTIConfig 原型用 ioConfig_t",
)

# ------------------------------------------------------------- bus_i2c.h ----
# G4 的 I2C 是 HAL 版（ev_irq / er_irq / af 字段与 F7 相同）
patch_replace(
    "drivers/bus_i2c.h",
    "#if defined(STM32F7) || defined(STM32H7) || defined(AT32F43x) \n"
    "    uint8_t ev_irq;",
    "#if defined(STM32F7) || defined(STM32H7) || defined(STM32G4) || defined(AT32F43x) \n"
    "    uint8_t ev_irq;",
    "i2cDevice_t 增加 G4 分支",
)

# ------------------------------------------------------------- bus_spi.h ----
patch_replace(
    "drivers/bus_spi.h",
    "#elif defined(STM32F7) || defined(STM32H7)\n"
    "#define SPI_IO_AF_CFG           IO_CONFIG(GPIO_MODE_AF_PP,",
    "#elif defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n"
    "#define SPI_IO_AF_CFG           IO_CONFIG(GPIO_MODE_AF_PP,",
    "SPI_IO_*_CFG 复用 F7/H7",
)
patch_replace(
    "drivers/bus_spi.h",
    "#if defined(STM32F7) || defined(STM32H7) || defined(AT32F43x)\n"
    "    uint8_t sckAF;",
    "#if defined(STM32F7) || defined(STM32H7) || defined(STM32G4) || defined(AT32F43x)\n"
    "    uint8_t sckAF;",
    "spiDevice_t 用 sckAF/misoAF/mosiAF",
)

# ----------------------------------------------------- bus_spi_hal_ll.c -----
# G4 的 SPI 与 F7 同构（LL 驱动、无 FIFO 差异），直接复用 F7 分支；
# bus_spi_stm32f7xx.h 里的 AF 查表用的是 GPIO_AFx_SPIn 宏，G4 同样有这些定义。
patch_replace(
    "drivers/bus_spi_hal_ll.c",
    "#elif defined(STM32F7)\n#include \"bus_spi_stm32f7xx.h\"",
    "#elif defined(STM32F7) || defined(STM32G4)\n#include \"bus_spi_stm32f7xx.h\"",
    "SPI 实现复用 F7 分支",
)

# ------------------------------------------------------- serial_usb_vcp.c ---
patch_replace(
    "drivers/serial_usb_vcp.c",
    "#elif defined(STM32F7) || defined(STM32H7)\n#include \"vcp_hal/usbd_cdc_interface.h\"",
    "#elif defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n#include \"vcp_hal/usbd_cdc_interface.h\"",
    "VCP 使用 HAL 版 usbd_cdc_interface",
)
# usbVcpInitHardware(): 初始化路径也要走 HAL 版（否则会落到 F4 的 USB_Init 老库）
patch_replace(
    "drivers/serial_usb_vcp.c",
    "#elif defined(STM32F7) || defined(STM32H7)\n    usbGenerateDisconnectPulse();",
    "#elif defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n    usbGenerateDisconnectPulse();",
    "usbVcpInitHardware 走 HAL USBD_Init",
)

# G4 有独立的 EXTI2_IRQn（与 F7/H7 相同，不像 F4 是 EXTI2_TS）
patch_replace(
    "drivers/exti.c",
    "#if defined(STM32F7) || defined(STM32H7)\n_EXTI_IRQ_HANDLER(EXTI2_IRQHandler);",
    "#if defined(STM32F7) || defined(STM32H7) || defined(STM32G4)\n_EXTI_IRQ_HANDLER(EXTI2_IRQHandler);",
    "EXTI2_IRQHandler 支持 G4",
)

# ------------------------------------------------------------ usbd_conf.h --
patch_replace(
    "vcp_hal/usbd_conf.h",
    "#elif defined(STM32H7)\n#include \"stm32h7xx_hal.h\"\n#else\n#error Unknown MCU",
    "#elif defined(STM32H7)\n#include \"stm32h7xx_hal.h\"\n"
    "#elif defined(STM32G4)\n#include \"stm32g4xx_hal.h\"\n"
    "#else\n#error Unknown MCU",
    "usbd_conf.h 支持 G4",
)

# ------------------------------------------------- usbd_cdc_interface.h ----
# CDC 轮询定时器：G4 的 TIM7 在部分 CMSIS 头里没有独立 IRQn（用 TIM6_DAC 共用向量）
# 而且 TIM7 与 DSHOT/蜂鸣器无冲突，换成 TIM6 更稳。
patch_replace(
    "vcp_hal/usbd_cdc_interface.h",
    "#define TIMusb                             TIM7\n"
    "#define TIMx_IRQn                        TIM7_IRQn\n"
    "#define TIMx_IRQHandler                  TIM7_IRQHandler\n"
    "#define TIMx_CLK_ENABLE                  __HAL_RCC_TIM7_CLK_ENABLE",
    "#if defined(STM32G4)\n"
    "#define TIMusb                             TIM6\n"
    "#define TIMx_IRQn                        TIM6_DAC_IRQn\n"
    "#define TIMx_IRQHandler                  TIM6_DAC_IRQHandler\n"
    "#define TIMx_CLK_ENABLE                  __HAL_RCC_TIM6_CLK_ENABLE\n"
    "#else\n"
    "#define TIMusb                             TIM7\n"
    "#define TIMx_IRQn                        TIM7_IRQn\n"
    "#define TIMx_IRQHandler                  TIM7_IRQHandler\n"
    "#define TIMx_CLK_ENABLE                  __HAL_RCC_TIM7_CLK_ENABLE\n"
    "#endif",
    "CDC 轮询定时器 G4 用 TIM6",
)

# ------------------------------------------------------------- adc_impl.h --
# G4 的 ADC 设备结构：channel + DMAMUX 请求 + HAL 句柄（句柄随结构体存放）
patch_replace(
    "drivers/adc_impl.h",
    "#elif defined(AT32F43x) \n"
    "    dma_channel_type* DMAy_Channelx;\n"
    "    uint32_t dmaMuxid; // dmamux request type\n"
    "#else\n"
    "    DMA_Channel_TypeDef* DMAy_Channelx;\n"
    "#endif\n"
    "#if defined(STM32F7) || defined(STM32H7)\n"
    "    ADC_HandleTypeDef ADCHandle;\n"
    "    DMA_HandleTypeDef DmaHandle;\n"
    "#endif",
    "#elif defined(STM32G4)\n"
    "    /* G4: DMA channel + DMAMUX request，HAL 句柄内嵌（同 F7/H7） */\n"
    "    DMA_Channel_TypeDef* DMAy_Channelx;\n"
    "    uint32_t dmaMuxId;\n"
    "    ADC_HandleTypeDef ADCHandle;\n"
    "    DMA_HandleTypeDef DmaHandle;\n"
    "#elif defined(AT32F43x) \n"
    "    dma_channel_type* DMAy_Channelx;\n"
    "    uint32_t dmaMuxid; // dmamux request type\n"
    "#else\n"
    "    DMA_Channel_TypeDef* DMAy_Channelx;\n"
    "#endif\n"
    "#if defined(STM32F7) || defined(STM32H7)\n"
    "    ADC_HandleTypeDef ADCHandle;\n"
    "    DMA_HandleTypeDef DmaHandle;\n"
    "#endif",
    "adcDevice_t 增加 G4 分支",
)

# --------------------------------------------------- timer_impl_hal.c ------
# G4 的 LL_DMA_InitTypeDef 没有 FIFO / burst 字段（DMAMUX 架构不分 FIFO）
patch_replace(
    "drivers/timer_impl_hal.c",
    "    init.Priority = LL_DMA_PRIORITY_HIGH;\n"
    "    init.FIFOMode = LL_DMA_FIFOMODE_ENABLE;\n"
    "    init.FIFOThreshold = LL_DMA_FIFOTHRESHOLD_FULL;\n"
    "    init.MemBurst = LL_DMA_MBURST_SINGLE;\n"
    "    init.PeriphBurst = LL_DMA_PBURST_SINGLE;",
    "    init.Priority = LL_DMA_PRIORITY_HIGH;\n"
    "#if !defined(STM32G4)\n"
    "    init.FIFOMode = LL_DMA_FIFOMODE_ENABLE;\n"
    "    init.FIFOThreshold = LL_DMA_FIFOTHRESHOLD_FULL;\n"
    "    init.MemBurst = LL_DMA_MBURST_SINGLE;\n"
    "    init.PeriphBurst = LL_DMA_PBURST_SINGLE;\n"
    "#endif",
    "timer DMA 初始化去掉 G4 不存在的 FIFO 字段",
)
patch_replace(
    "drivers/timer_impl_hal.c",
    "        init.Priority = LL_DMA_PRIORITY_HIGH;\n"
    "        init.FIFOMode = LL_DMA_FIFOMODE_ENABLE;\n"
    "        init.FIFOThreshold = LL_DMA_FIFOTHRESHOLD_FULL;\n"
    "        init.MemBurst = LL_DMA_MBURST_SINGLE;\n"
    "        init.PeriphBurst = LL_DMA_PBURST_SINGLE;",
    "        init.Priority = LL_DMA_PRIORITY_HIGH;\n"
    "#if !defined(STM32G4)\n"
    "        init.FIFOMode = LL_DMA_FIFOMODE_ENABLE;\n"
    "        init.FIFOThreshold = LL_DMA_FIFOTHRESHOLD_FULL;\n"
    "        init.MemBurst = LL_DMA_MBURST_SINGLE;\n"
    "        init.PeriphBurst = LL_DMA_PBURST_SINGLE;\n"
    "#endif",
    "DSHOT burst DMA 初始化去掉 G4 不存在的 FIFO 字段",
)

# ---------------------------------------------------------- fc/fc_init.c -----
# run#23 USB 早期初始化诊断：INAV 原生流程要等到 EEPROM、I2C 和 LED
# 初始化之后才调用 usbVcpInitHardware()。r22 无 COM 时无法判断是 USB
# 本身失败，还是之前某个外设初始化卡住。因此把 USB 初始化前移到
# IOInitGlobal() 之后、initEEPROM() 之前，并删除原位置调用。
# 若 r23 能枚举 COM，说明 USB 已工作，后续初始化仍有问题；若仍无 COM，
# 则问题被隔离到 systemInit/IOInitGlobal/USB 初始化路径。
patch_replace(
    "fc/fc_init.c",
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n",
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n\n"
    "#ifdef USE_VCP\n"
    "    /* run#23 diagnostic: enumerate USB before EEPROM/I2C init */\n"
    "    usbVcpInitHardware();\n"
    "#endif\n",
    "USB 初始化前移到 IOInitGlobal 之后",
)
patch_replace(
    "fc/fc_init.c",
    "#ifdef USE_VCP\n"
    "    // Early initialize USB hardware\n"
    "    usbVcpInitHardware();\n"
    "#endif\n\n"
    "    timerInit();",
    "    /* run#23: USB hardware was initialized before EEPROM */\n"
    "    timerInit();",
    "删除原位置 USB 初始化，避免重复初始化",
)

# ---------------------------------------------------------------- 自查 ------
# G4 引脚表是否已就位（由 build_all.sh 从 port/src/main/drivers 复制）
td = os.path.join(src, "drivers", "timer_def_stm32g4xx.h")
if os.path.isfile(td):
    n = sum(1 for l in read(td).split("\n") if l.startswith("#define DEF_TIM_AF__"))
    log("[info] timer_def_stm32g4xx.h 已就位，AF 条目 %d 条" % n)
else:
    log("[WARN] 缺少 drivers/timer_def_stm32g4xx.h，timer_def.h 的 G4 分支会编译失败")

if os.path.isfile(os.path.join(port, "src", "main", "drivers", "dma.h")):
    log("[info] drivers/dma.h 由 port 提供 G4 专用完整版，build_all.sh 已覆盖")
else:
    log("[WARN] port 未提供 G4 版 dma.h，DMA 描述符结构可能不兼容")

os.makedirs(port, exist_ok=True)
with open(os.path.join(port, "HEADER_PATCHES.md"), "w", encoding="utf-8") as f:
    f.write("# 通用头文件改动记录\n\n")
    f.write("由 patch_common_headers.sh 自动生成。按 build.log 逐轮核对。\n\n")
    f.write("```\n" + "\n".join(notes) + "\n```\n")
PYEOF

echo "通用头文件处理完成，记录见 port/HEADER_PATCHES.md"
