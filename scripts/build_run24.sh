#!/usr/bin/env bash
# Build run#24 minimal USB CDC diagnostic firmware.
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

OVERLAY="${GITHUB_WORKSPACE:-$WORK}/portrepo-run24"
rm -rf "$OVERLAY"
cp -a "$PORT" "$OVERLAY"

python3 - "$OVERLAY" <<'PYEOF'
from pathlib import Path
import sys

root = Path(sys.argv[1])

# 1) Restore the CMSIS/Betaflight 4.5.1 vector order: I2C4_EV, I2C4_ER, SPI4.
p = root / "src/main/startup/startup_stm32g474xx.s"
s = p.read_text(encoding="utf-8")
old = "\t.word\tFPU_IRQHandler\n\t.word\tSPI4_IRQHandler\n\t.word\tI2C4_EV_IRQHandler\n\t.word\tI2C4_ER_IRQHandler\n\t.word\t0\n"
new = "\t.word\tFPU_IRQHandler\n\t.word\tI2C4_EV_IRQHandler\n\t.word\tI2C4_ER_IRQHandler\n\t.word\tSPI4_IRQHandler\n\t.word\t0\n"
if old in s:
    s = s.replace(old, new, 1)
elif new not in s:
    raise SystemExit("startup vector anchor not found")
p.write_text(s, encoding="utf-8")

# 2) Replace INAV init() with the minimal USB diagnostic main.
p = root / "scripts/patch_common_headers.sh"
s = p.read_text(encoding="utf-8")
marker = "# ---------------------------------------------------------------- 自查 ------"
block = r'''# --------------------------------------------------------------- main.c -----
# run#24: bypass the full INAV init path and run only clock + USB CDC.
patch_replace(
    "main.c",
    "#else\nint main(void)\n{\n#endif\n    init();",
    "#else\nextern void g4UsbDiagMain(void);\nint main(void)\n{\n#endif\n    g4UsbDiagMain();",
    "run24 最小 USB 诊断入口",
)

'''
if "run#24: bypass the full INAV init path" not in s:
    if marker not in s:
        raise SystemExit("patch_common_headers marker not found")
    s = s.replace(marker, block + marker, 1)
    p.write_text(s, encoding="utf-8")

# 3) Add LED stage codes and the minimal USB CDC main to the G4 PCD BSP.
p = root / "src/main/vcp_hal/usbd_conf_stm32g4xx.c"
s = p.read_text(encoding="utf-8")
if '#include "drivers/system.h"' not in s:
    s = s.replace('#include "platform.h"', '#include "platform.h"\n#include "drivers/system.h"', 1)

diag_globals = r'''
/* ------------------------------------------------------------------------- */
/* run#24 minimal USB diagnostic: PC14/PC15 stage-code LEDs                   */
/* ------------------------------------------------------------------------- */
static volatile uint8_t g4DiagEvent;

static void g4DiagLeds(bool on)
{
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_14 | GPIO_PIN_15,
                      on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void g4DiagDelayMs(uint32_t ms)
{
    HAL_Delay(ms);
}

static void g4DiagBlinkOnce(uint8_t code)
{
    for (uint8_t i = 0; i < code; i++) {
        g4DiagLeds(true);
        g4DiagDelayMs(180);
        g4DiagLeds(false);
        g4DiagDelayMs(180);
    }
    g4DiagDelayMs(700);
}

static void g4DiagLedsInit(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_14 | GPIO_PIN_15;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &gpio);
    g4DiagLeds(false);
}

'''
if "static volatile uint8_t g4DiagEvent;" not in s:
    s = s.replace("PCD_HandleTypeDef hpcd;\n", "PCD_HandleTypeDef hpcd;\n" + diag_globals, 1)

# Event codes set from USB callbacks.
s = s.replace(
    "void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *hpcd)\n{",
    "void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *hpcd)\n{\n    g4DiagEvent = 10;",
    1,
)
s = s.replace(
    "void HAL_PCD_ResetCallback(PCD_HandleTypeDef *hpcd)\n{",
    "void HAL_PCD_ResetCallback(PCD_HandleTypeDef *hpcd)\n{\n    g4DiagEvent = 9;",
    1,
)
s = s.replace(
    "USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *pdev, uint8_t dev_addr)\n{",
    "USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *pdev, uint8_t dev_addr)\n{\n    g4DiagEvent = 11;",
    1,
)

# Stage codes around HAL_PCD_Init and PMA setup.
s = s.replace(
    "USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *pdev)\n{",
    "USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *pdev)\n{\n    g4DiagBlinkOnce(2);",
    1,
)
s = s.replace(
    "    /* 静态 PMA 分配（G4 没有 FIFO 共享，必须逐端点指定） */",
    "    g4DiagBlinkOnce(3);\n\n    /* 静态 PMA 分配（G4 没有 FIFO 共享，必须逐端点指定） */",
    1,
)
s = s.replace(
    "    HAL_PCDEx_PMAConfig(&hpcd, CDC_CMD_EP,  PCD_SNG_BUF, PMA_CDC_CMD_ADDR);\n\n    return USBD_OK;",
    "    HAL_PCDEx_PMAConfig(&hpcd, CDC_CMD_EP,  PCD_SNG_BUF, PMA_CDC_CMD_ADDR);\n\n    g4DiagBlinkOnce(4);\n    return USBD_OK;",
    1,
)

if "void g4UsbDiagMain(void)" not in s:
    s += r'''

/* ------------------------------------------------------------------------- */
/* run#24: minimal clock + USB CDC enumeration, no INAV peripherals.          */
/* ------------------------------------------------------------------------- */
extern USBD_HandleTypeDef USBD_Device;

void g4UsbDiagMain(void)
{
    HAL_Init();
    systemInit();
    __enable_irq();

    g4DiagLedsInit();
    g4DiagBlinkOnce(1);              /* clock + systemInit + SysTick OK */

    /* Direct PA12 disconnect pulse, without INAV IOInitGlobal(). */
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_12;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &gpio);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_RESET);
    HAL_Delay(200);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);

    if (USBD_Init(&USBD_Device, &VCP_Desc, 0) != USBD_OK) {
        g4DiagEvent = 90;
    } else {
        g4DiagBlinkOnce(5);          /* USBD_Init / LL_Init returned */
    }

    if (USBD_RegisterClass(&USBD_Device, USBD_CDC_CLASS) != USBD_OK) {
        g4DiagEvent = 91;
    } else {
        g4DiagBlinkOnce(6);          /* CDC class registered */
    }

    if (USBD_CDC_RegisterInterface(&USBD_Device, &USBD_CDC_fops) != USBD_OK) {
        g4DiagEvent = 92;
    } else {
        g4DiagBlinkOnce(7);          /* CDC interface registered */
    }

    if (USBD_Start(&USBD_Device) != USBD_OK) {
        g4DiagEvent = 93;
    } else {
        g4DiagBlinkOnce(8);          /* USB device started */
    }

    for (;;) {
        uint8_t code = g4DiagEvent ? g4DiagEvent : 8;
        for (uint8_t i = 0; i < code; i++) {
            g4DiagLeds(true);
            HAL_Delay(180);
            g4DiagLeds(false);
            HAL_Delay(180);
        }
        HAL_Delay(1000);
    }
}
'''
p.write_text(s, encoding="utf-8")
print("run#24 minimal USB diagnostic patches applied")
PYEOF

bash "$OVERLAY/scripts/build_all.sh" \
    --work "$WORK" \
    --port "$OVERLAY" \
    --inav-ref "$INAV_REF" \
    --bf-ref "$BF_REF" \
    --skip-build false
