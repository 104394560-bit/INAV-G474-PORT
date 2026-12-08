#!/usr/bin/env bash
# Build run#28: run#27 plus the fix for the one link error run#27 hit.
#
# run#27 compiled all 393 objects; the only failure was
#   fc_init.c: undefined reference to `sysTickUptime'
# because that variable is STATIC_UNIT_TESTED (plain `static` in a normal
# build) inside drivers/time.c. run#28 drops the extern and uses the public
# millis() accessor, which just returns the same variable and never spins the
# way micros() does.
#
# Everything else is unchanged from run#27:
#   1. native INAV init order (USB back where upstream puts it),
#   2. register-only PA12 disconnect pulse for STM32G4,
#   3. raw stage markers 1-8 so the next result is unambiguous,
#   4. SysTick self-test: a 5 Hz burst only if the 1 kHz tick is dead.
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

mkdir -p "$WORK"
OVERLAY="${GITHUB_WORKSPACE:-$WORK}/portrepo-run28"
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
# run#28: raw-register LED markers. They must work before HAL, SysTick, clocks
# or any INAV driver exist, so they can prove how far init() actually got.
raw_helper = r"""
/* run#28: raw PC14/PC15 marker, no HAL, IRQ or clock init required. */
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

/* run#28: ~2 s of 5 Hz flashing, independent of LED polarity. Only used to
 * report a dead SysTick, which would hang every INAV delay() call. */
void g4RawBurst(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
    (void)RCC->AHB2ENR;

    GPIOC->MODER = (GPIOC->MODER & ~((3U << 28) | (3U << 30)))
                 | (1U << 28) | (1U << 30);

    for (uint8_t i = 0; i < 10; i++) {
        GPIOC->BSRR = (1U << 14) | (1U << 15);
        for (volatile uint32_t d = 0; d < 3000000U; d++) { }
        GPIOC->BRR = (1U << 14) | (1U << 15);
        for (volatile uint32_t d = 0; d < 3000000U; d++) { }
    }
}
"""
patch_replace(
    "main.c",
    "static void loopbackInit(void)\n{",
    raw_helper + "\nstatic void loopbackInit(void)\n{",
    "run#28 纯寄存器阶段码函数",
)
patch_replace(
    "main.c",
    "#else\nint main(void)\n{\n#endif\n    init();",
    "#else\nint main(void)\n{\n#endif\n    g4RawMark(1);\n    init();",
    "run#28 main 入口阶段码 1",
)

# ---------------------------------------------------------- fc/fc_init.c -----
# Native upstream order is kept untouched here. run#23-#26 moved
# usbVcpInitHardware() earlier, which made it run before IOInitGlobal() and
# therefore before the IO record table existed; that is not upstream behaviour
# and is removed in run#28.
patch_replace(
    "fc/fc_init.c",
    "void init(void)\n{",
    "extern void g4RawMark(uint8_t code);\n"
    "extern void g4RawBurst(void);\n\n"
    "void init(void)\n{",
    "run#28 阶段码声明（只声明公开符号，sysTickUptime 是 time.c 内部的 static）",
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
    "    g4RawMark(4);\n"
    "    {\n"
    "        /* run#28: a dead 1 kHz SysTick hangs every delay() call, including\n"
    "         * usbGenerateDisconnectPulse(). Burn ~0.1 s and see if it advanced.\n"
    "         * millis() is the public accessor; sysTickUptime itself is static. */\n"
    "        timeMs_t t0 = millis();\n"
    "        for (volatile uint32_t d = 0; d < 2000000U; d++) { }\n"
    "        if (millis() == t0) {\n"
    "            g4RawBurst();\n"
    "        }\n"
    "    }\n",
    "systemInit 后阶段码 4 + SysTick 自检",
)
patch_replace(
    "fc/fc_init.c",
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n",
    "    // initialize IO (needed for all IO operations)\n"
    "    IOInitGlobal();\n"
    "    g4RawMark(5);\n",
    "IOInitGlobal 后阶段码 5",
)
patch_replace(
    "fc/fc_init.c",
    "    readEEPROM();\n",
    "    readEEPROM();\n"
    "    g4RawMark(6);\n",
    "readEEPROM 后阶段码 6",
)
patch_replace(
    "fc/fc_init.c",
    "#ifdef USE_VCP\n"
    "    // Early initialize USB hardware\n"
    "    usbVcpInitHardware();\n"
    "#endif\n",
    "    g4RawMark(7);\n"
    "#ifdef USE_VCP\n"
    "    // Early initialize USB hardware\n"
    "    usbVcpInitHardware();\n"
    "#endif\n"
    "    g4RawMark(8);\n",
    "USB 前后阶段码 7/8",
)

# ------------------------------------------------------------ usb_io.c -----
# Replace the stock disconnect pulse for G4 only. It previously called
# IOGetByTag()/IOConfigGPIO()/delay(200), none of which is safe to depend on
# this early, and a failure there silently kills USB bring-up.
patch_replace(
    "drivers/usb_io.c",
    "void usbGenerateDisconnectPulse(void)\n"
    "{\n"
    "    /* Pull down PA12 to create USB disconnect pulse */\n"
    "    IO_t usbPin = IOGetByTag(IO_TAG(PA12));\n"
    "    IOConfigGPIO(usbPin, IOCFG_OUT_OD);\n"
    "\n"
    "    IOLo(usbPin);\n"
    "\n"
    "    delay(200);\n"
    "\n"
    "    IOHi(usbPin);\n"
    "}\n",
    "void usbGenerateDisconnectPulse(void)\n"
    "{\n"
    "#if defined(STM32G4)\n"
    "    /* run#28: pure-register PA12 disconnect pulse.\n"
    "     * The generic implementation needs the IO record table and a working\n"
    "     * delay(); neither can be assumed at this point in init(). */\n"
    "    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;\n"
    "    (void)RCC->AHB2ENR;\n"
    "\n"
    "    GPIOA->MODER = (GPIOA->MODER & ~(3U << 24)) | (1U << 24);\n"
    "    GPIOA->OTYPER |= (1U << 12);\n"
    "    GPIOA->BSRR = (1U << (12 + 16));\n"
    "\n"
    "    for (volatile uint32_t d = 0; d < 6000000U; d++) { }\n"
    "\n"
    "    GPIOA->BSRR = (1U << 12);\n"
    "#else\n"
    "    /* Pull down PA12 to create USB disconnect pulse */\n"
    "    IO_t usbPin = IOGetByTag(IO_TAG(PA12));\n"
    "    IOConfigGPIO(usbPin, IOCFG_OUT_OD);\n"
    "\n"
    "    IOLo(usbPin);\n"
    "\n"
    "    delay(200);\n"
    "\n"
    "    IOHi(usbPin);\n"
    "#endif\n"
    "}\n",
    "G4 断开脉冲改为纯寄存器实现",
)

'''

s = s[:start] + new_block + s[end:]
p.write_text(s, encoding="utf-8")
print("run#28 native-order patches applied")
PYEOF

bash "$OVERLAY/scripts/build_all.sh" \
    --work "$WORK" \
    --port "$OVERLAY" \
    --inav-ref "$INAV_REF" \
    --bf-ref "$BF_REF" \
    --skip-build false
