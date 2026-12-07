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

#pragma once

#define TARGET_BOARD_IDENTIFIER "BEG4"
#define USBD_PRODUCT_STRING     "BETAFPVG473"

// Status LEDs (from board resource: LED 1 = C15, LED 2 = C14)
#define LED0                    PC15
#define LED1                    PC14

// Beeper (resource: BEEPER = PA8)
#define BEEPER                  PA8
#define BEEPER_INVERTED

// *************** Gyro & ACC (ICM42688P @ SPI1) **************
#define USE_TARGET_IMU_HARDWARE_DESCRIPTORS

#define USE_SPI
#define USE_SPI_DEVICE_1
#define SPI1_SCK_PIN            PA5
#define SPI1_MISO_PIN           PA6
#define SPI1_MOSI_PIN           PA7

#define USE_IMU_ICM42605
#define IMU_ICM42605_ALIGN      CW180_DEG
#define ICM42605_CS_PIN         PA4
#define ICM42605_SPI_BUS        BUS_SPI1
#define ICM42605_EXTI_PIN       PC4

// *************** I2C (Baro & Mag, external) *****************
// NOTE: This board routes I2C1 onto PA13/PA14 (the SWD pins), matching the
// user's remapped resource. Once configured this disables SWD debug.
#define USE_I2C
#define USE_I2C_DEVICE_1
#define I2C1_SCL                PA13
#define I2C1_SDA                PA14

#define USE_BARO
#define BARO_I2C_BUS            BUS_I2C1
#define USE_BARO_BMP280
#define USE_BARO_DPS310
#define USE_BARO_SPL06

#define USE_MAG
#define MAG_I2C_BUS             BUS_I2C1
#define USE_MAG_QMC5883
#define USE_MAG_HMC5883
#define USE_MAG_IST8310

// *************** Blackbox flash (M25P16 16MB @ SPI3) ********
#define USE_SPI_DEVICE_3
#define SPI3_SCK_PIN            PB3
#define SPI3_MISO_PIN           PB4
#define SPI3_MOSI_PIN           PB5

#define USE_FLASHFS
#define USE_FLASH_M25P16
#define M25P16_SPI_BUS          BUS_SPI3
#define M25P16_CS_PIN           PB9
#define ENABLE_BLACKBOX_LOGGING_ON_SPIFLASH_BY_DEFAULT

// *************** UART / USB *********************************
#define USE_VCP

// UART1 - DJI SBUS receiver input (resource: TX PA9 / RX PA10)
#define USE_UART1
#define UART1_RX_PIN            PA10
#define UART1_TX_PIN            PA9

// UART2 - GPS (resource: TX PA2 / RX PA3)
#define USE_UART2
#define UART2_RX_PIN            PA3
#define UART2_TX_PIN            PA2

// UART3 - onboard Serial ELRS (resource: TX PB10 / RX PB11)
#define USE_UART3
#define UART3_RX_PIN            PB11
#define UART3_TX_PIN            PB10

// UART4 - DJI O4 HD MSP DisplayPort (resource: TX PC10 / RX PC11)
#define USE_UART4
#define UART4_RX_PIN            PC11
#define UART4_TX_PIN            PC10

#define SERIAL_PORT_COUNT       5

// *************** ADC (VBAT PA0 / CURR PA1) ******************
#define USE_ADC
#define ADC_INSTANCE                ADC1
#define ADC1_DMA_OPT                0
#define ADC_CHANNEL_1_PIN           PA0
#define ADC_CHANNEL_2_PIN           PA1
#define VBAT_ADC_CHANNEL            ADC_CHN_1
#define CURRENT_METER_ADC_CHANNEL   ADC_CHN_2

#define DEFAULT_FEATURES        (FEATURE_CURRENT_METER | FEATURE_VBAT | FEATURE_OSD | FEATURE_GPS)

// *************** GPS ****************************************
// GPS receiver on UART2. u-blox M10 (BZ-121) - UBLOX protocol, 115200.
#define USE_GPS
#define USE_GPS_PROTO_UBLOX

// *************** DJI O4 HD OSD ******************************
#define USE_OSD
#define USE_MSP_DISPLAYPORT
#define USE_DJI_HD_OSD

#define USE_SERIAL_4WAY_BLHELI_INTERFACE

#define TARGET_IO_PORTA         0xffff
#define TARGET_IO_PORTB         0xffff
#define TARGET_IO_PORTC         0xffff

#define MAX_PWM_OUTPUT_PORTS    4
#define USE_DSHOT
#define USE_ESC_SENSOR

// *************** 接收机变体（编译期二选一）********************
// 由 CMakeLists.txt 传入 G4_RX_VARIANT_CRSF 或 G4_RX_VARIANT_SBUS。
// 启用 USE_TARGET_CONFIG，让 target.c 里的 targetConfiguration() 设置
// 默认 serialrx_provider 与串口功能，做到"刷哪个用哪个"。
#if defined(G4_RX_VARIANT_CRSF) && defined(G4_RX_VARIANT_SBUS)
#error "只能定义一个接收机变体宏"
#endif
#if !defined(G4_RX_VARIANT_CRSF) && !defined(G4_RX_VARIANT_SBUS)
#error "必须定义 G4_RX_VARIANT_CRSF 或 G4_RX_VARIANT_SBUS"
#endif

#define USE_TARGET_CONFIG

#if defined(G4_RX_VARIANT_CRSF)
#  define G4_DEFAULT_SERIALRX_PROVIDER   SERIALRX_CRSF
#  define G4_DEFAULT_RX_PORT             SERIAL_PORT_USART3
#  define G4_DEFAULT_RX_BAUD             420000
#  define G4_RX_VARIANT_NAME             "ELRS/CRSF"
#else
#  define G4_DEFAULT_SERIALRX_PROVIDER   SERIALRX_SBUS
#  define G4_DEFAULT_RX_PORT             SERIAL_PORT_USART1
#  define G4_DEFAULT_RX_BAUD             100000
#  define G4_RX_VARIANT_NAME             "DJI/SBUS"
#endif
