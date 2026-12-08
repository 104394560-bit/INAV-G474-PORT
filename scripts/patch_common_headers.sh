#!/usr/bin/env bash
# =============================================================================
# 给 INAV 的通用头文件补 STM32G4 支持。
#
# 策略（刻意保守，避免改坏 INAV 上游文件）：
#   * drivers/dma.h  —— 由 port/src/main/drivers/dma.h 提供 G4 专用完整版，
#                       build_all.sh 会整体覆盖（CI 只编 G4 target，安全）。
#                       这里不再做任何锚点替换。
#   * platform.h     —— 用精确锚点幂等插入 CMSIS 头包含；找不到锚点就
#                       WARN 跳过（首轮编译会报缺类型，属可迭代错误）。
#
# 所有实际改动记录到 port/HEADER_PATCHES.md，便于按 build.log 核对。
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
import sys, os
inav, port = sys.argv[1], sys.argv[2]
src = os.path.join(inav, "src", "main")
notes = []
def log(s): print(s); notes.append(s)

# ----------------------------------------------------------- platform.h -----
p = os.path.join(src, "platform.h")
if os.path.isfile(p):
    t = open(p, encoding="utf-8", errors="surrogateescape").read()
    if "STM32G4" in t:
        log("[skip] platform.h 已含 STM32G4")
    else:
        anchor = None
        for a in ("#elif defined(STM32F7)", "#elif defined(STM32F4)",
                  "#ifdef STM32F7", "#ifdef STM32F4"):
            if a in t:
                anchor = a; break
        g4_inc = ("\n// --- STM32G4 series (added by G4 port) ---\n"
                  "#elif defined(STM32G4)\n"
                  "#include \"stm32g4xx.h\"\n"
                  "#include \"system_stm32g4xx.h\"\n\n")
        if anchor:
            t = t.replace(anchor, g4_inc + anchor, 1)
            log("[patch] platform.h 插入 STM32G4 CMSIS 头 (锚点: %s)" % anchor)
            open(p, "w", encoding="utf-8", errors="surrogateescape").write(t)
        else:
            log("[WARN] platform.h 未找到系列判断锚点。请手工在 platform.h 加入:")
            log("        #elif defined(STM32G4) / #include \"stm32g4xx.h\"")
else:
    log("[WARN] 未找到 platform.h")

# ------------------------------------------------------ config_streamer.h ----
# G4 只支持 64-bit 双字编程，streamer 的 buffer 必须是 8 字节（默认走 4）。
# 不注入这一分支的话，impl_write_word 拿到的 buffer 只有 4 字节有效数据，
# 双字编程会写进未初始化的高 4 字节。
p = os.path.join(src, "config", "config_streamer.h")
if os.path.isfile(p):
    t = open(p, encoding="utf-8", errors="surrogateescape").read()
    if "defined(STM32G4)" in t:
        log("[skip] config_streamer.h 已含 STM32G4 分支")
    else:
        anchor = "#elif defined(STM32H7)"
        g4_buf = ("#elif defined(STM32G4)\n"
                  "/* G4 only supports 64-bit double-word programming */\n"
                  "#define CONFIG_STREAMER_BUFFER_SIZE 8\n")
        if anchor in t:
            t = t.replace(anchor, g4_buf + anchor, 1)
            open(p, "w", encoding="utf-8", errors="surrogateescape").write(t)
            log("[patch] config_streamer.h 插入 G4 分支 (CONFIG_STREAMER_BUFFER_SIZE=8)")
        else:
            log("[WARN] config_streamer.h 未找到 '#elif defined(STM32H7)' 锚点，需手工加 G4 分支")
else:
    log("[WARN] 未找到 config/config_streamer.h")

if os.path.isfile(os.path.join(port, "src", "main", "drivers", "dma.h")):
    log("[info] drivers/dma.h 由 port 提供 G4 专用完整版，build_all.sh 已覆盖")
else:
    log("[WARN] port 未提供 G4 版 dma.h，DMA 描述符结构可能不兼容")

os.makedirs(port, exist_ok=True)
with open(os.path.join(port, "HEADER_PATCHES.md"), "w", encoding="utf-8") as f:
    f.write("# 通用头文件改动记录\n\n")
    f.write("由 patch_common_headers.sh 自动生成。首轮编译后请按 build.log 核对。\n\n")
    f.write("```\n" + "\n".join(notes) + "\n```\n")
PYEOF

echo "通用头文件处理完成，记录见 port/HEADER_PATCHES.md"
