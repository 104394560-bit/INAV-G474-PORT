/*
 * This file is part of INAV Project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, the contents of this file may be used under the terms
 * of the GNU General Public License Version 3, as described below:
 *
 * This file is free software: you may copy, redistribute and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

#include <stdint.h>

#include "platform.h"

#include "drivers/bus.h"
#include "drivers/io.h"
#include "drivers/pwm_mapping.h"
#include "drivers/timer.h"
#include "drivers/pinio.h"
#include "drivers/sensor.h"

// ICM42688P on SPI1, CS PA4, EXTI PC4. Auto-detected as variant 42688P.
BUSDEV_REGISTER_SPI_TAG(busdev_icm42688, DEVHW_ICM42605, ICM42605_SPI_BUS, ICM42605_CS_PIN, ICM42605_EXTI_PIN, 0, DEVFLAGS_NONE, IMU_ICM42605_ALIGN);

timerHardware_t timerHardware[] = {
    // Motors 1-4 (resource: M1 PB0, M2 PB1, M3 PB6, M4 PC13)
    DEF_TIM(TIM3, CH3, PB0,  TIM_USE_OUTPUT_AUTO, TIMER_OUTPUT_NONE, 0),  // S1
    DEF_TIM(TIM3, CH4, PB1,  TIM_USE_OUTPUT_AUTO, TIMER_OUTPUT_NONE, 0),  // S2
    DEF_TIM(TIM4, CH1, PB6,  TIM_USE_OUTPUT_AUTO, TIMER_OUTPUT_NONE, 0),  // S3

    // PC13 only exposes complementary (N) timer channels on G4:
    // TIM1_CH1N (AF4) or TIM8_CH4N (AF6). DShot on the N channel needs
    // verification; fall back to DShot bitbang if the N channel DMA path
    // is not usable by INAV's timer code.
    DEF_TIM(TIM1, CH1N, PC13, TIM_USE_OUTPUT_AUTO, TIMER_OUTPUT_N_CHANNEL, 0),  // S4
};

const int timerHardwareCount = sizeof(timerHardware) / sizeof(timerHardware[0]);

// ---------------------------------------------------------------------------
// 接收机默认配置（USE_TARGET_CONFIG 钩子，在 createDefaultConfig 时被调用）
//
// 两份固件的唯一差异在这里：由 CMake 传入的 G4_RX_VARIANT_* 宏决定
// 默认接收机协议与承载它的串口。刷完后无需进 CLI 改 serialrx_provider。
//
//   CRSF 版：板载 ELRS 接在 UART3 (PB11/PB10)，CRSF 420000
//   SBUS 版：大疆 SBUS 接在 UART1 (PA10/PA9)，SBUS 100000（inverted）
//
// 注：SERIALRX 的波特率由协议层固定（CRSF/SBUS 各自内置），不需要也不应
// 通过 portConfigs 的 baudrateIndex 设置；这里只指定功能掩码。
// ---------------------------------------------------------------------------
#ifdef USE_TARGET_CONFIG

#include "fc/config.h"
#include "io/serial.h"
#include "rx/rx.h"

// 变体选择：只有显式定义了 G4_RX_VARIANT_SBUS 才走 SBUS，其余（含
// G4_RX_VARIANT_CRSF 或宏意外缺失）一律按板载 ELRS/CRSF 兜底。
// 这样即使 COMPILE_DEFINITIONS 没生效，也不会刷出一份"无接收机"的固件。
#if defined(G4_RX_VARIANT_SBUS) && !defined(G4_RX_VARIANT_CRSF)
#  define G4_RX_USE_SBUS 1
#else
#  define G4_RX_USE_SBUS 0
#endif

void targetConfiguration(void)
{
    // 串口功能分配：GPS / MSP / O4 图传保持通用默认，仅覆盖接收机口
#if G4_RX_USE_SBUS
    serialConfigMutable()->portConfigs[SERIAL_PORT_USART1].functionMask = FUNCTION_RX_SERIAL;
    rxConfigMutable()->receiverType     = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_SBUS;
    // 大疆/标准 SBUS 为反相信号；若你的接收机输出非反相 SBUS，
    // 刷机后在 CLI 里执行 set serialrx_inverted = ON 即可。
    rxConfigMutable()->serialrx_inverted = 0;
#else
    serialConfigMutable()->portConfigs[SERIAL_PORT_USART3].functionMask = FUNCTION_RX_SERIAL;
    rxConfigMutable()->receiverType     = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_CRSF;
    rxConfigMutable()->serialrx_inverted = 0;
#endif
}

#endif // USE_TARGET_CONFIG
