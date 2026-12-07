# =============================================================================
# BETAFPVG473 (Matrix 1S 3IN1) —— 两个接收机变体固件
#
#   BETAFPVG473_CRSF  : 板载 Serial ELRS (CRSF) @ UART3，刷这个用 ELRS
#   BETAFPVG473_SBUS  : 大疆遥控器 SBUS @ UART1，刷这个用 SBUS
#
# 两份固件共用同一套源码与引脚定义，仅通过编译宏切换"默认接收机 +
# 默认串口功能分配"（见 target.h / target.c 的 targetConfiguration）。
# 这样刷完无需在 CLI 里改 serialrx_provider，插上对应接收机即可工作。
# CRSF 与 SBUS 两个协议都编进固件（common.h 默认开启），差异只在默认值。
# =============================================================================

# 变体 1：ELRS / CRSF（板载接收机，UART3）
target_stm32g474ce(BETAFPVG473_CRSF G4_RX_VARIANT_CRSF)

# 变体 2：DJI SBUS（外置接收机，UART1）
target_stm32g474ce(BETAFPVG473_SBUS G4_RX_VARIANT_SBUS)
