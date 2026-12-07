#!/usr/bin/env bash
# =============================================================================
# 从 INAV 已有的 F7 / AT32 驱动派生 STM32G4 "初稿"文件。
#
# 目的：让 src/main 下所有被 cmake 引用的源文件都存在，从而第一次 CI 编译
#       能够真正启动，并把"API/寄存器不兼容"的具体报错暴露在 build.log 里。
#
# 重要：机械替换（F7->G4）不会自动适配 G4 的寄存器差异（DMAMUX、ADC345、
#       PCD、时钟树等）。这些是"可编译迭代的骨架"，不是成品驱动。
#       port/src/main/ 下已手写的 G4 特化文件优先级最高，脚本不会覆盖它们。
#
# 迭代方式：跑一次 CI -> 看 build.log -> 逐个修正报错文件 -> 重跑。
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
[ -n "$INAV" ] && [ -n "$PORT" ] || { echo "用法: gen_g4_drivers.sh --inav <dir> --port <dir>" >&2; exit 1; }

SRC="$INAV/src/main"

# 映射: "目标G4文件|来源INAV文件|替换来源系列"
# 来源优先用 F7（HAL），DMA 用 AT32F43x（同为 channel+DMAMUX 架构）。
MAP=(
    "drivers/system_stm32g4xx.c|drivers/system_stm32f7xx.c|f7"
    "drivers/adc_stm32g4xx.c|drivers/adc_stm32f7xx.c|f7"
    "drivers/serial_uart_stm32g4xx.c|drivers/serial_uart_stm32f7xx.c|f7"
    "drivers/timer_stm32g4xx.c|drivers/timer_stm32f7xx.c|f7"
    "config/config_streamer_stm32g4.c|config/config_streamer_stm32f7.c|f7"
    "vcp_hal/usbd_conf_stm32g4xx.c|vcp_hal/usbd_conf_stm32f7xx.c|f7"
    "drivers/dma_stm32g4xx.c|drivers/dma_at32f43x.c|at32"
)

for entry in "${MAP[@]}"; do
    dst="${entry%%|*}"; rest="${entry#*|}"
    src="${rest%%|*}"; kind="${rest##*|}"

    # 若 port 里已提供手写版，跳过
    if [ -f "$PORT/src/main/$dst" ]; then
        echo "  [skip] $dst （port 已提供手写版）"
        continue
    fi
    if [ ! -f "$SRC/$src" ]; then
        echo "  [WARN] 来源缺失 $SRC/$src ，跳过 $dst"
        continue
    fi

    mkdir -p "$(dirname "$SRC/$dst")"
    # 机械替换：仅把系列名/寄存器头改为 G4，逻辑保持 F7/AT32 形状，
    # 编译错误会在 build.log 里清晰指出需要逐个适配的地方。
    sed -e 's/STM32F7/STM32G4/g' \
        -e 's/STM32F7xx/STM32G4xx/g' \
        -e 's/stm32f7xx/stm32g4xx/g' \
        -e 's/AT32F43x/STM32G4/g' \
        -e 's/stm32f7/stm32g4/g' \
        "$SRC/$src" > "$SRC/$dst"
    echo "  [gen ] $dst  <- $src ($kind)  [初稿, 待按 build.log 适配]"
done

echo "G4 驱动初稿派生完成。这些文件是可编译迭代的骨架，不是成品驱动。"
