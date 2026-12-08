#!/usr/bin/env bash
# =============================================================================
# INAV STM32G474 (BETAFPVG473) 移植 —— 完整构建流水线
#
# 做四件事：
#   1. 浅克隆 INAV 源码
#   2. 从 Betaflight 同步 STM32G4 的 CMSIS / HAL / startup / linker 库
#   3. 把 port/ 下的补丁文件注入 INAV 源码树
#   4. cmake + ninja 编译出两个接收机版本的 hex
#
# 供 GitHub Actions 调用，也可在任何 Linux / Gitpod / WSL 里直接运行。
# 幂等：重复运行会复用已克隆的源码。
# =============================================================================
set -euo pipefail

log()  { echo "==> $*"; }
warn() { echo "!!  $*" >&2; }
die()  { echo "XX  $*" >&2; exit 1; }

# ---------------------------------------------------------------- 参数解析 --
WORK=""; PORT=""; INAV_REF="maintenance-10.x"; BF_REF="master"; SKIP_BUILD="false"
while [ $# -gt 0 ]; do
    case "$1" in
        --work)       WORK="$2";       shift 2;;
        --port)       PORT="$2";       shift 2;;
        --inav-ref)   INAV_REF="$2";   shift 2;;
        --bf-ref)     BF_REF="$2";     shift 2;;
        --skip-build) SKIP_BUILD="$2"; shift 2;;
        *) die "未知参数: $1";;
    esac
done
[ -n "$WORK" ] || WORK="$(pwd)/work"
[ -n "$PORT" ] || PORT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$WORK"
INAV="$WORK/inav"
BF="$WORK/betaflight"

log "工作目录     : $WORK"
log "补丁目录     : $PORT"
log "INAV 版本    : $INAV_REF"
log "Betaflight   : $BF_REF"

# ------------------------------------------------------------ 1. 克隆 INAV --
if [ ! -d "$INAV/.git" ]; then
    log "[1/6] 克隆 INAV ($INAV_REF) ..."
    git clone --depth 1 -b "$INAV_REF" https://github.com/iNavFlight/inav.git "$INAV"
else
    log "[1/6] INAV 已存在，跳过克隆"
fi
# 有些 INAV 版本把第三方库放在 submodule / 由 CMake 下载，尽量补齐
( cd "$INAV" && git submodule update --init --recursive --depth 1 ) 2>/dev/null || \
    warn "submodule 更新失败或为空（不一定影响，CMake 会自行下载工具链）"

# -------------------------------------------------- 2. 克隆 Betaflight(G4库) --
if [ ! -d "$BF/.git" ]; then
    log "[2/6] 稀疏克隆 Betaflight ($BF_REF) 的 G4 库 ..."
    git clone --depth 1 --filter=blob:none --sparse -b "$BF_REF" \
        https://github.com/betaflight/betaflight.git "$BF"
    ( cd "$BF" && git sparse-checkout set \
        lib/main/STM32G4 \
        src/platform/STM32/startup \
        src/platform/STM32/link \
        src/platform/STM32/vcp \
        src/platform/STM32 )
else
    log "[2/6] Betaflight 已存在，跳过克隆"
fi

# ---------------------------------------------------- 3. 同步 G4 底层库 -------
log "[3/6] 同步 STM32G4 CMSIS / HAL / startup / linker 到 INAV 树 ..."
BF_G4="$BF/lib/main/STM32G4"
[ -d "$BF_G4/Drivers/STM32G4xx_HAL_Driver" ] || die "找不到 BF 的 STM32G4xx_HAL_Driver，请检查 BF_REF"

mkdir -p "$INAV/lib/main/STM32G4/Drivers"
cp -r "$BF_G4/Drivers/CMSIS"                 "$INAV/lib/main/STM32G4/Drivers/" 2>/dev/null || warn "CMSIS 拷贝失败"
cp -r "$BF_G4/Drivers/STM32G4xx_HAL_Driver"  "$INAV/lib/main/STM32G4/Drivers/" 2>/dev/null || warn "HAL 拷贝失败"

# ST HAL USB Device Library 的 Core/CDC/MSC 层是 MCU 无关的，
# 直接复用 INAV 自带的 F7 版本，放到 G4 库树下（usbd_conf 由 port 提供）。
F7_MW="$INAV/lib/main/STM32F7/Middlewares/ST/STM32_USB_Device_Library"
G4_MW="$INAV/lib/main/STM32G4/Middlewares/ST/STM32_USB_Device_Library"
if [ -d "$F7_MW" ] && [ ! -d "$G4_MW" ]; then
    mkdir -p "$(dirname "$G4_MW")"
    cp -r "$F7_MW" "$G4_MW"
    log "    复用 F7 的 USB Device Library Core/CDC/MSC（HAL 版，与 MCU 无关）"
else
    warn "F7 USB Device Library 未找到；USB VCP 需在迭代阶段补齐"
fi

# startup / linker：优先用 port 自带的 INAV 版本，BF 的只作兜底。
#
# 为什么不能直接用 BF 的：
#   * BF 的 startup 里有 `bl persistentObjectInit`（BF 专有）和
#     `_sfastram_bss` / `_efastram_bss` 两个符号，INAV 都没有 → run#10 链接
#     阶段必定 "undefined reference"。
#   * BF 的 stm32_flash_g474.ld 里 `INCLUDE "stm32_flash_g4_split.ld"`，
#     而该文件不在 -L 搜索路径里 → run#10 实测报
#     "cannot open linker script file stm32_flash_g4_split.ld"。
# port/src/main/startup 与 port/src/main/target/link 下是本工程按 INAV 约定
# 自写的版本（后面第 4/6 步会整体覆盖到 INAV 树里），这里只是先放兜底。
mkdir -p "$INAV/src/main/startup"
if [ -f "$PORT/src/main/startup/startup_stm32g474xx.s" ]; then
    log "    startup: 使用 port 自带 startup_stm32g474xx.s（INAV 版）"
else
    STARTUP_SRC="$(find "$BF/src/platform/STM32/startup" -type f -iname '*g474*.s' | head -1 || true)"
    if [ -n "$STARTUP_SRC" ]; then
        cp "$STARTUP_SRC" "$INAV/src/main/startup/startup_stm32g474xx.s"
        warn "    未提供 port 版 startup，临时用 BF 的 $(basename "$STARTUP_SRC")（链接会失败）"
    else
        warn "未找到 G474 startup .s，需手工提供"
    fi
fi

mkdir -p "$INAV/src/main/target/link"
if [ -f "$PORT/src/main/target/link/stm32_flash_g474.ld" ]; then
    log "    linker : 使用 port 自带 stm32_flash_g474.ld（INAV 版）"
else
    LINKER_SRC="$(find "$BF/src/platform/STM32/link" -type f \( -iname '*g474*.ld' -o -iname '*g4*.ld' \) | head -1 || true)"
    if [ -n "$LINKER_SRC" ]; then
        cp "$LINKER_SRC" "$INAV/src/main/target/link/stm32_flash_g474.ld"
        warn "    未提供 port 版链接脚本，临时用 BF 的 $(basename "$LINKER_SRC")（链接会失败）"
    else
        warn "未找到 G474 linker .ld，需手工提供"
    fi
fi

# Betaflight 的 STM32G4 HAL 库只有 stm32g4xx_hal_conf_template.h，
# 没有实际的 stm32g4xx_hal_conf.h；而 stm32g4xx_hal.h 会无条件 include 它。
# run#5 中 INAV 的 settings.rb 编译类型探测文件正是缺此头文件而中断，
# 报 "No types resolved" 并使 ninja 第一步失败。这里由 port 提供裁剪版。
HAL_CONF_SRC="$PORT/lib/STM32G4/stm32g4xx_hal_conf.h"
HAL_CONF_DST="$INAV/lib/main/STM32G4/Drivers/STM32G4xx_HAL_Driver/Inc"
if [ -f "$HAL_CONF_SRC" ]; then
    mkdir -p "$HAL_CONF_DST"
    cp "$HAL_CONF_SRC" "$HAL_CONF_DST/stm32g4xx_hal_conf.h"
    log "    补充 HAL 配置: stm32g4xx_hal_conf.h（来自 port/lib/STM32G4）"
else
    die "缺少 $HAL_CONF_SRC —— 请把新版 port 的 lib/STM32G4/ 目录同步到仓库"
fi

# ------------------------------------------------------- 4. 注入补丁文件 ------
log "[4/6] 注入移植补丁 ..."
# cmake 模块
cp "$PORT"/cmake/*.cmake "$INAV/cmake/"
# target 目录
mkdir -p "$INAV/src/main/target/BETAFPVG473"
cp "$PORT"/target/BETAFPVG473/* "$INAV/src/main/target/BETAFPVG473/"
# MCU 胶水层源码（按 INAV 源码树相对路径摆放）—— 手写的 G4 特化文件优先
if [ -d "$PORT/src/main" ]; then
    ( cd "$PORT/src/main" && find . -type f -print0 | while IFS= read -r -d '' f; do
          mkdir -p "$INAV/src/main/$(dirname "$f")"
          cp "$f" "$INAV/src/main/$f"
      done )
fi

# 从 INAV 现有的 F7 / AT32 驱动派生其余 G4 初稿（仅补 port 里没手写的部分）
log "    派生 G4 驱动初稿（从 F7/AT32 实现）..."
bash "$PORT/scripts/gen_g4_drivers.sh" --inav "$INAV" --port "$PORT" 2>&1 | sed 's/^/    /'

# 对 INAV 通用头文件注入 STM32G4 条件分支（dma.h / platform.h 等）
log "    注入通用头文件的 STM32G4 分支..."
bash "$PORT/scripts/patch_common_headers.sh" --inav "$INAV" --port "$PORT" 2>&1 | sed 's/^/    /'

# 在 cmake/stm32.cmake 注册新 MCU 系列（若尚未注册）
if ! grep -q 'include(stm32g4)' "$INAV/cmake/stm32.cmake"; then
    sed -i '/include(stm32h7)/a include(stm32g4)' "$INAV/cmake/stm32.cmake"
    log "    已在 cmake/stm32.cmake 追加 include(stm32g4)"
else
    log "    stm32.cmake 已注册 stm32g4"
fi

# ------------------------------------------------------------ 5. CMake 配置 --
log "[5/6] CMake 配置（首次会自动下载 ARM GCC 工具链，约需 1-3 分钟）..."
cd "$INAV"
mkdir -p build
cd build
cmake -DWARNINGS_AS_ERRORS=OFF -DMAIN_COMPILE_OPTIONS=-pipe -G Ninja .. 2>&1 | tee cmake-configure.log

# ------------------------------------------------------------ 6. 编译 --------
if [ "$SKIP_BUILD" = "true" ]; then
    log "[6/6] --skip-build=true，跳过编译（源码树已备好在 $INAV）"
else
    log "[6/6] 编译两个固件变体 ..."
    # 列出实际生成的 target 名，避免硬编码猜测
    ninja -t targets all 2>/dev/null | grep -i 'BETAFPVG473' | head -30 || true
    # 重要：编译失败必须让脚本非零退出，否则 Actions 会显示"假绿勾"。
    # 日志仍由 workflow 的 if: always() 步骤收集并上传，红叉 + 日志两不误。
    BUILD_FAILED=0
    for TGT in BETAFPVG473_CRSF BETAFPVG473_SBUS; do
        log "    ninja $TGT"
        # -k 0：出错后继续编译，尽量把这一轮的所有编译错误一次性暴露出来。
        # 不加的话每轮 CI 只能看到第一个失败文件，一次修一个，迭代效率极低。
        if ninja -j2 -k 0 "$TGT" 2>&1 | tee "build-$TGT.log"; then
            log "    $TGT 编译成功"
        else
            warn "$TGT 编译失败（见 build-$TGT.log，属预期内的迭代起点）"
            BUILD_FAILED=1
        fi
    done
    log "产物汇总："
    find . -maxdepth 1 -type f \( -name '*.hex' -o -name '*.bin' \) -printf '    %f  %s bytes\n' 2>/dev/null || true
    if [ "$BUILD_FAILED" -ne 0 ]; then
        log "!! 本轮有固件编译失败，脚本非零退出，CI 将显示红叉；build.log 仍会作为 artifact 上传"
        exit 1
    fi
fi

log "完成。源码树: $INAV"
