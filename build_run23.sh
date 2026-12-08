#!/usr/bin/env bash
# Build run#23 from an isolated overlay so the main port tree stays unchanged.
set -euo pipefail

PORT=""; WORK=""; INAV_REF="9.1.0"; BF_REF="master"
while [ $# -gt 0 ]; do
    case "$1" in
        --port) PORT="$2"; shift 2;;
        --work) WORK="$2"; shift 2;;
        --inav-ref) INAV_REF="$2"; shift 2;;
        --bf-ref) BF_REF="$2"; shift 2;;
        *) echo "unknown argument: $1" >&2; exit 1;;
    esac
done
[ -n "$PORT" ] && [ -n "$WORK" ] || { echo "usage: $0 --port <dir> --work <dir> [--inav-ref tag] [--bf-ref tag]" >&2; exit 1; }

OVERLAY="${GITHUB_WORKSPACE:-$WORK}/portrepo-run23"
rm -rf "$OVERLAY"
cp -a "$PORT" "$OVERLAY"

python3 - "$OVERLAY" <<'PYEOF'
from pathlib import Path
import sys

root = Path(sys.argv[1])

# 1) Match the STM32G474 CMSIS/Betaflight vector order: SPI4 precedes I2C4.
p = root / "src/main/startup/startup_stm32g474xx.s"
s = p.read_text(encoding="utf-8")
old = "\t.word\tFPU_IRQHandler\n\t.word\tI2C4_EV_IRQHandler\n\t.word\tI2C4_ER_IRQHandler\n\t.word\tSPI4_IRQHandler\n\t.word\t0\n"
new = "\t.word\tFPU_IRQHandler\n\t.word\tSPI4_IRQHandler\n\t.word\tI2C4_EV_IRQHandler\n\t.word\tI2C4_ER_IRQHandler\n\t.word\t0\n"
if old in s:
    s = s.replace(old, new, 1)
elif new not in s:
    raise SystemExit("startup vector anchor not found")
p.write_text(s, encoding="utf-8")

# 2) Move USB initialization before EEPROM/I2C/LED initialization.
p = root / "scripts/patch_common_headers.sh"
s = p.read_text(encoding="utf-8")
marker = "# ---------------------------------------------------------------- 自查 ------"
block = r'''# ---------------------------------------------------------- fc/fc_init.c -----
# run#23 diagnostic: enumerate USB before EEPROM/I2C/LED initialization.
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

'''
if "run#23 diagnostic: enumerate USB" not in s:
    if marker not in s:
        raise SystemExit("patch_common_headers marker not found")
    s = s.replace(marker, block + marker, 1)
    p.write_text(s, encoding="utf-8")
print("run#23 overlay patches applied")
PYEOF

bash "$OVERLAY/scripts/build_all.sh" \
    --work "$WORK" \
    --port "$OVERLAY" \
    --inav-ref "$INAV_REF" \
    --bf-ref "$BF_REF" \
    --skip-build false
