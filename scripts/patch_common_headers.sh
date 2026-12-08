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
patch_before(
    "platform.h",
    "#elif defined(STM32F7)\n",
    "// --- STM32G4 series (added by G4 port) ---\n"
    "#elif defined(STM32G4)\n"
    "#include \"stm32g4xx.h\"\n"
    "#include \"system_stm32g4xx.h\"\n\n",
    "STM32G4 CMSIS 头",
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
