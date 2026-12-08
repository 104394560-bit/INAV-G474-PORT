#!/usr/bin/env bash
# Build run#26: raw-register stage markers from the first line of main().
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

OVERLAY="${GITHUB_WORKSPACE:-$WORK}/portrepo-run26"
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

new_block = r'''# --------------------------------------------------------------- main.c -----
# run#26: raw-register LED marker. This must work before HAL, SysTick, clocks
# or any INAV driver are initialized, so it can prove that main() was reached.
raw_helper = r"""
/* run#26: raw PC14/PC15 marker, no HAL or interrupts required. */
void g4RawMark(uint8_t code)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
    (void)RCC->AHB2ENR;

    GPIOC->MODER = (GPIOC->MODER & ~((3U << 28) | (3U << 30)))
                 | (1U << 28) | (1U << 30);
    GPIOC->BRR = (1U << 14) | (1U << 15);

    for (uint8_t i = 0; i < code; i++) {
        GPIOC->BSRR = (1U << 14) | (1U << 15);
        for (volatile uint32_t d = 0; d < 4000000U; d++) { }
        GPIOC->BRR = (1U << 14) | (1U << 15);
        for (volatile uint32_t d = 0; d < 4000000U; d++) { }
    }
    for (volatile uint32_t d = 0; d < 8000000U; d++) { }
}
"""
patch_replace(
    "main.c",
    "static void loopbackInit(void)\n{",
    raw_helper + "\nstatic void loopbackInit(void)\n{",
    "run#26 纯寄存器阶段码函数",
)
patch_replace(
    "main.c",
    "#else\nint main(void)\n{\n#endif\n    init();",
    "#else\nint main(void)\n{\n#endif\n    g4RawMark(1);\n    init();",
    "run#26 main 入口阶段码 1",
)

# ---------------------------------------------------------- fc/fc_init.c -----
patch_replace(
    "fc/fc_init.c",
    "void init(void)\n{",
    "extern void g4RawMark(uint8_t code);\n\nvoid init(void)\n{",
    "run#26 阶段码声明",
)
patch_replace(
    "fc/fc_init.c",
    "#ifdef USE_HAL_DRIVER\n"
    "    HAL_Init();\n"
    "#endif\n",
    "#ifdef USE_HAL_DRIVER\n"
    "    HAL_Init();\n"
    "#endif\n"
    "    g4RawMark(2);\n",
    "HAL_Init 后阶段码 2",
)
patch_replace(
    "fc/fc_init.c",
    "    printfSupportInit();\n",
    "    printfSupportInit();\n"
    "    g4RawMark(3);\n",
    "printfSupportInit 后阶段码 3",
)
patch_replace(
    "fc/fc_init.c",
    "    systemInit();\n",
    "    systemInit();\n"
    "    g4RawMark(4);\n",
    "systemInit 后阶段码 4",
)
patch_replace(
    "fc/fc_init.c",
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n",
    "    g4RawMark(5);\n"
    "#ifdef USE_VCP\n"
    "    usbVcpInitHardware();\n"
    "#endif\n"
    "    g4RawMark(6);\n\n"
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n"
    "    g4RawMark(7);\n",
    "USB 前移并加入阶段码 5/6/7",
)
patch_replace(
    "fc/fc_init.c",
    "#ifdef USE_VCP\n"
    "    // Early initialize USB hardware\n"
    "    usbVcpInitHardware();\n"
    "#endif\n\n"
    "    timerInit();",
    "    /* run#26: USB was initialized before IOInitGlobal */\n"
    "    timerInit();",
    "删除原位置 USB 初始化",
)
patch_replace(
    "fc/fc_init.c",
    "    readEEPROM();\n",
    "    readEEPROM();\n"
    "    g4RawMark(8);\n",
    "EEPROM 后阶段码 8",
)

'''
s = s[:start] + new_block + s[end:]
p.write_text(s, encoding="utf-8")
print("run#26 raw stage-marker patches applied")
PYEOF

bash "$OVERLAY/scripts/build_all.sh" \
    --work "$WORK" \
    --port "$OVERLAY" \
    --inav-ref "$INAV_REF" \
    --bf-ref "$BF_REF" \
    --skip-build false
