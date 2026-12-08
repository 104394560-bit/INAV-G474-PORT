#!/usr/bin/env bash
# Build run#25: native INAV init, but enumerate USB before IOInitGlobal().
set -euo pipefail

PORT=""; WORK=""; INAV_REF="9.1.0"; BF_REF="4.5.1"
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

OVERLAY="${GITHUB_WORKSPACE:-$WORK}/portrepo-run25"
rm -rf "$OVERLAY"
cp -a "$PORT" "$OVERLAY"

python3 - "$OVERLAY" <<'PYEOF'
from pathlib import Path
import sys

root = Path(sys.argv[1])
p = root / "scripts/patch_common_headers.sh"
s = p.read_text(encoding="utf-8")

start_marker = "# ---------------------------------------------------------- fc/fc_init.c -----"
end_marker = "# ---------------------------------------------------------------- 自查 ------"
start = s.find(start_marker)
end = s.find(end_marker)
if start < 0 or end < 0 or end <= start:
    raise SystemExit("fc_init patch section not found")

new_block = r'''# ---------------------------------------------------------- fc/fc_init.c -----
# run#25: run#24 proved the USB stack works when initialized before the full
# INAV peripheral setup. Move USB startup ahead of IOInitGlobal(), which was
# the last unverified step between run#23 and the working minimal image.
patch_replace(
    "fc/fc_init.c",
    "void init(void)\n{",
    "extern void g4Run25Mark(uint8_t code);\n\nvoid init(void)\n{",
    "run#25 阶段码声明",
)
patch_replace(
    "fc/fc_init.c",
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n",
    "    /* run#25: bring up USB before global GPIO/resource init */\n"
    "    g4Run25Mark(1);\n"
    "#ifdef USE_VCP\n"
    "    usbVcpInitHardware();\n"
    "#endif\n"
    "    g4Run25Mark(2);\n\n"
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n"
    "    g4Run25Mark(3);\n",
    "USB 初始化前移到 IOInitGlobal 之前",
)
patch_replace(
    "fc/fc_init.c",
    "#ifdef USE_VCP\n"
    "    // Early initialize USB hardware\n"
    "    usbVcpInitHardware();\n"
    "#endif\n\n"
    "    timerInit();",
    "    /* run#25: USB was initialized before IOInitGlobal */\n"
    "    timerInit();",
    "删除原位置 USB 初始化，避免重复初始化",
)
patch_replace(
    "fc/fc_init.c",
    "    readEEPROM();\n",
    "    readEEPROM();\n"
    "    g4Run25Mark(4);\n",
    "EEPROM 读取完成阶段码",
)

'''
s = s[:start] + new_block + s[end:]
p.write_text(s, encoding="utf-8")

# Add a tiny exported stage-code helper next to the USB BSP.
p = root / "src/main/vcp_hal/usbd_conf_stm32g4xx.c"
s = p.read_text(encoding="utf-8")
helper = r'''
/* run#25: PC14/PC15 stage-code helper used by fc_init.c */
static void g4Run25Leds(bool on)
{
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_14 | GPIO_PIN_15,
                      on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void g4Run25Mark(uint8_t code)
{
    static bool ledsReady = false;
    if (!ledsReady) {
        GPIO_InitTypeDef gpio = {0};
        gpio.Pin = GPIO_PIN_14 | GPIO_PIN_15;
        gpio.Mode = GPIO_MODE_OUTPUT_PP;
        gpio.Pull = GPIO_NOPULL;
        gpio.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(GPIOC, &gpio);
        g4Run25Leds(false);
        ledsReady = true;
    }

    for (uint8_t i = 0; i < code; i++) {
        g4Run25Leds(true);
        HAL_Delay(120);
        g4Run25Leds(false);
        HAL_Delay(120);
    }
    HAL_Delay(400);
}
'''
if "void g4Run25Mark(uint8_t code)" not in s:
    s += helper
p.write_text(s, encoding="utf-8")
print("run#25 USB-before-IO patches applied")
PYEOF

bash "$OVERLAY/scripts/build_all.sh" \
    --work "$WORK" \
    --port "$OVERLAY" \
    --inav-ref "$INAV_REF" \
    --bf-ref "$BF_REF" \
    --skip-build false
