# INAV → STM32G474（BETAFPVG473 / Matrix 1S 3IN1）移植工程

> **一句话现状**：这是一套**可一键云端编译、可迭代**的移植工程骨架 + 第一批驱动代码，**不是刷上就能飞的成品固件**。两个 `.hex` 只有在云端编译通过并经过硬件验证之后才成立。请务必先读完底部的「风险与边界」。

> **当前迭代（run#6 修复，2026-12-08）**：CMake 配置**完全通过**（319 targets、ARM GCC 自动就绪），第一次真正进入 C 源码编译。首个阻塞是 `config_streamer_stm32g4.c` 的 `conflicting types` —— 我把通用层的 `config_streamer_init/write/flush` 也自己实现了一遍，而 INAV 的约定是各 MCU 只提供三个 `impl_*` 函数。本轮按 F7 结构重写为纯 impl 层，并给 `config_streamer.h` 注入 G4 的 8 字节 buffer 分支（G4 只能 64-bit 双字编程）；同时 CI 改为 `ninja -k 0`，一轮暴露全部错误。**本次需替换 4 个文件**（见 5.1）。

---

## 1. 这套东西解决了什么

之前卡住的三个死结：

| 死结 | 本工程的解法 |
|---|---|
| 你的电脑 / 我的机器都**没有 ARM 编译工具链**，WSL 被拦、源码整包下载损坏 | 全部搬到 **GitHub Actions / Docker**：云端装工具、拉源码、编译，你只需 fork + 点一下 |
| INAV 源码里**根本没有 STM32G4 这个 MCU 系列** | 工程自动从 Betaflight 同步经过验证的 G4 CMSIS/HAL/startup/链接脚本，并注入 INAV 构建系统 |
| 你需要 **CRSF(ELRS) / SBUS 两个版本**，刷哪个用哪个 | CMake 生成两个固件 target，用编译宏 + `targetConfiguration()` 设置默认接收机与串口，刷完即插即用 |

**这不是承诺能出可飞固件**——而是把项目从「反复评估」推进到「能真正启动编译循环、能拿到第一份真实编译日志」。G4 是全新 MCU 系列，第一次编译必然报大量错误，那才是真正的迭代起点。

---

## 2. 目录结构

```
port/
├── README.md                        本文件
├── Dockerfile                       本地/云端编译镜像（可选）
├── .github/workflows/build.yml      ★ GitHub Actions 一键编译 + 上传 hex/日志
├── scripts/
│   ├── build_all.sh                 ★ 总流水线：克隆→同步库→注入→编译
│   ├── gen_g4_drivers.sh            从 INAV F7/AT32 派生 G4 驱动初稿
│   └── patch_common_headers.sh     给 platform.h 等注入 STM32G4 分支
├── cmake/
│   ├── stm32g4.cmake               ★ G4 MCU 系列构建定义（仿 F7/HAL）
│   └── stm32g4-usb.cmake           USB Device 库路径（复用 F7 的通用栈）
├── target/BETAFPVG473/
│   ├── CMakeLists.txt              ★ 两个固件 target：_CRSF / _SBUS
│   ├── target.h                    ★ 硬件引脚/传感器/变体宏
│   └── target.c                    ★ 定时器映射 + 默认接收机配置
└── src/main/                        G4 特有驱动（注入到 INAV 源码树）
    ├── drivers/dma.h                G4 专用（channel + DMAMUX 描述符）
    ├── drivers/dma_stm32g4xx.c      DMAMUX DMA 实现
    ├── target/system_stm32g4xx.c    时钟树 HSI→PLL 168MHz
    └── config/config_streamer_stm32g4.c   Flash 配置写入（2KB 页/双 Bank）
```

★ = 已成型、可直接使用的部分。其余驱动为「初稿/骨架」，需按编译日志校准。

---

## 3. 怎么用（推荐：GitHub Actions，你不需要任何本地环境）

1. 在 GitHub 新建仓库，把 **`port/` 里的全部内容**放到仓库**根目录**（即 `build.yml` 位于 `.github/workflows/`、`Dockerfile` 与 `scripts/` 在根）。
2. 打开仓库 **Actions** 页 → 选 **"Build INAV G474 (BETAFPVG473)"** → **Run workflow**。
   - `inav_ref`：默认 `maintenance-10.x`（INAV 10.x）
   - `bf_ref`：默认 `master`（Betaflight，G4 库来源）
3. 等几分钟，在 **Artifacts** 下载：
   - `BETAFPVG473_CRSF.hex` / `BETAFPVG473_SBUS.hex`（**若编译通过才出现**）
   - **`build.log`**（一定有，最关键）
4. 把 `build.log` 发给我 → 我按报错逐个修 → 更新文件 → 你重跑 Actions。**这就是迭代循环。**

**备选：Docker**（你本机有 Docker 时）
```bash
cd port
docker build -t inav-g4 .
docker run --rm -v "$PWD/out:/out" inav-g4
# 产物在 out/，含 build.log
```

---

## 4. 两个接收机版本

| 固件 | 接收机 | 串口 | 协议 | 默认波特率 |
|---|---|---|---|---|
| `BETAFPVG473_CRSF.hex` | 板载 Serial ELRS | UART3 (PB11/PB10) | CRSF | 420000 |
| `BETAFPVG473_SBUS.hex` | 大疆遥控器 SBUS | UART1 (PA10/PA9) | SBUS | 100000 |

两个协议都编进固件（`common.h` 默认开启），差异只在**默认值**；刷对应版本后无需进 CLI 改 `serialrx_provider`。
若大疆 SBUS 是非反相信号，刷机后在 CLI 执行 `set serialrx_inverted = ON`。

串口分配（4 个 UART 刚好够）：UART1=SBUS / UART2=GPS(北征 BZ-121, u-blox M10) / UART3=板载 ELRS / UART4=O4 图传 MSP DisplayPort；I2C1(PA13/PA14)=气压计+QMC5883L 罗盘。

> ⚠️ I2C 被你重映射到了 **PA13/PA14（SWD 引脚）**，一旦起用就没有 ST-Link 调试口了。这也是强烈建议准备一块**非主力试验板**的原因。

---

## 5. 当前完成度（诚实清单）

| 层 | 状态 | 说明 |
|---|---|---|
| 云端编译流水线（CI/Docker/脚本） | ✅ 完成 | 能自动拉源码、同步 G4 库、注入、触发编译、上传日志/hex |
| CMake 构建集成 | ✅ 完成 | `stm32g4.cmake` 已挂进 `include(stm32g4)`，仿 F7/HAL |
| Target 硬件定义 | ✅ 完成 | 引脚、SPI/I2C/UART、ICM42688P、双接收机变体 |
| 时钟树 / DMA / Flash 写入 | 🟡 手写初稿 | 寄存器宏名需按 `build.log` 校准 |
| ADC / UART / Timer / USB / IO 定义 | 🟠 派生骨架 | 由脚本从 F7 机械替换生成，寄存器级不兼容，**必然报错** |
| 通用头文件（platform.h 等） | 🟡 幂等注入 | 找不到锚点会 WARN，需人工确认 |
| 两个可刷 `.hex` | 🔴 未产出 | 依赖编译通过 + 硬件验证 |

**预期**：编译阶段大概率**报大量寄存器/类型/API 不匹配的错误**。这是正常的、也是设计好的——它把「INAV 通用层 ↔ G4 硬件」的所有差异点一次性列全，我据此逐个补齐。没有这一步，任何"我写完了"都是假话。

### 5.1 云端迭代记录

| 运行 | 结果 | 卡点 | 处理 |
|---|---|---|---|
| run#1 / #2 | 未进入编译 | 仓库私有导致克隆/下载失败 | 仓库设为 PUBLIC 后解决 |
| **run#3** | **配置阶段 FATAL_ERROR** | `get_stm32_target_features()` 在 configure 阶段用 `arm-none-eabi-gcc -E -dD -D<NAME> target.h` 单独预处理 `target.h` 提取 `USE_*` 特性，此时 CMake 的 `COMPILE_DEFINITIONS`（变体宏）尚未生效，于是 `target.h` 里的 `#error "必须定义 G4_RX_VARIANT_*"` 让预处理器返回非零，CMake 报 `error extracting features for stm32 target BETAFPVG473_CRSF` | **已修**：变体判断从 `target.h` 全部移到 `target.c` 的 `targetConfiguration()`；`target.h` 只保留 `#define USE_TARGET_CONFIG`，不再有 `#error`、不再依赖变体宏。`target.c` 增加兜底：只有显式定义 `G4_RX_VARIANT_SBUS` 才走 SBUS，其余按板载 ELRS/CRSF |
| run#4 | 未回传日志 | 情况未知 | — |
| **run#5** | **绿勾，但编译实际失败** | ① `src/utils/settings.rb` 编译类型探测文件时，`stm32g4xx_hal.h` 找不到 `stm32g4xx_hal_conf.h`（BF 的 G4 库只有 `..._conf_template.h`）→ `No types resolved` → `ninja` 第一步 `FAILED`；② 命令行同时出现 `-DHSE_VALUE=8000000`（INAV 全局）与 `-DHSE_VALUE=0`（本工程）；③ **`build_all.sh` 用 `\|\| warn` 吞掉 ninja 失败、脚本退出 0，Actions 显示"假绿勾"** | **已修**：① 新增 `lib/STM32G4/stm32g4xx_hal_conf.h`（裁剪版，只启用实际编译的 HAL 模块，时钟常量用 `!defined` 保护避免重定义），由 `build_all.sh` 复制到 G4 HAL `Inc/`；② `cmake/stm32g4.cmake` 去掉 `HSE_VALUE=0`；③ `build_all.sh` 记录失败并在末尾 `exit 1`，CI 变红叉，日志仍由 `if: always()` 步骤上传 |
| **run#6** | **CMake 配置通过，进入 C 源码编译；首个文件失败** | `config_streamer_stm32g4.c:34/47/94: conflicting types for 'config_streamer_init' / 'config_streamer_write' / 'config_streamer_flush'` —— 我的初版把 INAV 通用层（`config_streamer.c` 里的 init/start/write/flush/finish）也实现了，而 INAV 的约定是各 MCU **只**提供 `config_streamer_impl_unlock` / `_lock` / `_write_word` 三个函数（对照 `config_streamer_stm32f7.c`）。另：G4 只支持 64-bit 双字编程，`config_streamer.h` 里 buffer 必须 8 字节而非默认 4 | **已修**：① `config_streamer_stm32g4.c` 按 F7 结构重写，只留三个 impl 函数；擦除按 2KB 页 + Bank 计算，编程用 `FLASH_TYPEPROGRAM_DOUBLEWORD`，并加 `#if CONFIG_STREAMER_BUFFER_SIZE != 8 #error` 编译期校验；② `patch_common_headers.sh` 给 `config_streamer.h` 注入 `#elif defined(STM32G4) → CONFIG_STREAMER_BUFFER_SIZE 8`；③ `build_all.sh` 改用 `ninja -k 0`，一轮暴露全部编译错误 |
| **run#7** | **编译期报错，集中在驱动层** | `io.c: #error "Unknown target type"`、`timer_def_stm32g4xx.h` 缺失、`rcc.h` 无 `RCC_APB1ENR_TIMxEN`、`utils.h` 的 `assert_failed_timer_definition_table_size_mismatch`（F7 的 14 项定时器表被机械派生到只有 12 个定时器的 G474） | **已修**：新增 `timer_stm32g4xx.c`（12 项表：TIM1-8/15-17/20）、`timer_def_stm32g4xx.h`（由 BF 的 G4 AF 表生成 102 条 `DEF_TIM_AF__`）、`rcc.c`（G4 的 `APB1ENR1`）、`system_stm32g4xx.c`；`patch_common_headers.sh` 增 `io.c` / `rcc.h` 的 G4 分支 |
| **run#8** | **431 个错误**（`timer_impl_hal.c` 98、`adc_stm32g4xx.c` 94、`bus_spi_hal_ll.c` 70、`usbd_conf_stm32g4xx.c` 32 …） | 5 个根因：① G4 的 LL 头不被 `stm32g4xx_hal.h` 自动包含 → `LL_DMA_*`/`LL_TIM_*`/`LL_SPI_*` 全未声明；② G4 的 DMA 是 channel+DMAMUX，没有 stream/FIFO/burst 字段；③ ADC 是 ADC345 架构（`ADC_CLOCK_SYNC_PCLK_DIV4`、需 `HAL_ADCEx_Calibration_Start`）；④ USB 是 FS Device（HAL PCD），不是 OTG；⑤ G4 没有 `RCC_APB2ENR_ADC1EN` 之类的 F7 宏 | **已修**：`stm32g4xx_hal_conf.h` 在 `USE_FULL_LL_DRIVER` 下手动 include 11 个 LL 头；`dma.h` 加 `LL_DMA_STREAM_x → LL_DMA_CHANNEL_x` 兼容宏（不改上游 `timer_impl_hal.c`）；重写 `adc_stm32g4xx.c` / `usbd_conf_stm32g4xx.c` / `rcc.c` / `timer_stm32g4xx.c`；`timer_def_stm32g4xx.h` 误用 `TIM8_CH4` 改为 `TIM1_CH1N`（PC13 只有互补通道） |
| **run#9** | **只剩 1 个根因**（`[549/551]`，逼近链接） | `usbd_conf_stm32g4xx.c:64: 'GPIO_AF10_USB' undeclared` —— G4 的 `stm32g4xx_hal_gpio_ex.h` 里没有该宏（F7 有） | **已修**：文件内 `#ifndef GPIO_AF10_USB / #define 0x0A` 兜底；同时预修 4 个会导致链接失败的点：`cmake/stm32g4.cmake` 加 `DISABLE_MSC`（`USE_FLASHFS` 会让 INAV 自动挂 MSC，而 G4 无 `usb_msc_*`）、`dma_stm32g4xx.c` 改用 `HAL_NVIC_*`、`serial_usb_vcp.c` 的 `usbVcpInitHardware` 走 `USBD_Init`、`exti.c` 补 `EXTI2_IRQHandler` |
| **run#10** | **547/547 个目标文件全部编译通过，卡在链接** | `ld: cannot open linker script file stm32_flash_g4_split.ld` —— 用的是 BF 的 `stm32_flash_g474.ld`，里面 `INCLUDE "stm32_flash_g4_split.ld"`，而 BF 的 split 脚本没被搬过来；另外 BF 的 startup 里有 `bl persistentObjectInit` 与 `_sfastram_bss`/`_efastram_bss`（INAV 无此符号），就算脚本能打开也会接着报 undefined reference | **已修**：自写 `src/main/target/link/stm32_flash_g474.ld`（G474 存储组织：16K 向量表 / 8K config / 488K 固件 / 96K SRAM / 32K CCM，提供 `__config_start`、`_estack`、`__fastram_bss_*` 等 INAV 需要的符号，去掉 G4 没有的 ITCM）；自写 `src/main/startup/startup_stm32g474xx.s`（删 `persistentObjectInit`、fastram 符号改名、恢复 `bl __libc_init_array`）；`build_all.sh` 改为 port 版优先、BF 版仅兜底 |
| run#11（进行中） | 目标：链接通过、产出两个 hex | 可能出现：`.ld` 段定义/内存溢出、仍缺符号 | 按 `run11.log` 继续修 |

> 已核实：`target_stm32`（`cmake/stm32.cmake:349-350, 367`）确实把 `COMPILE_DEFINITIONS` 传给编译器；run#5 的编译命令行里同时出现了 `-DG4_RX_VARIANT_CRSF` / `-DG4_RX_VARIANT_SBUS`，说明 run#3 的修复生效、两个变体宏在编译期有效，两个 hex 会有真实差异。
>
> 关于 run#5 的另外两条 warning：`__FPU_PRESENT` 重定义来自 INAV 通用 `cortex-m4f.cmake`，官方 F4/F7 target 同样存在，无害；`settings.rb` 的 `resolve_types` 之所以抛错，本质是 `fatal error` 让 `test.cpp` 编译中断、没有输出类型诊断，而不是 warning 本身。补齐 `hal_conf.h` 后该步即可通过。

---

## 6. 关键技术与风险

- **容量**：512KB Flash。INAV 导航栈（定点/定高/返航 + GPS/MAG/BARO + O4 MSP DisplayPort）官方同级固件实测约 440–470KB，理论上塞得进；`common.h` 对 ≤512KB 目标已自动裁掉 MAVLink/Geozone 等大块。加 G4 HAL 开销后余量很紧，真溢出按「多余 RX 协议 → VTX 遥测 → 黑匣子」顺序裁。**以实际编译 size 为准**。
- **USB/VCP**：G4 是普通 USB FS Device（非 OTG），INAV 的 `vcpf4` 用不了，改走 HAL PCD；这是最容易卡住的一环。
- **PC13 电机输出**：G4 上 PC13 只暴露互补(N)定时器通道，DShot 需验证 DMA 路径，必要时改 DShot bitbang。
- **刷机风险（务必遵守）**：
  1. 刷之前**先备份 Betaflight 的 `diff all`**；
  2. 3IN1 把 ESC 和接收机集成在同一板，时钟/PWM 配错可能**电机乱转或板子失联**；
  3. 首次上电与试飞**务必卸桨**，先用 ST-Link/DFU 确认能正常枚举 USB；
  4. 建议用**非主力板 + ST-Link** 做实验，不要用唯一一块能飞的机器冒险。

---

## 7. 下一步（我们的分工）

- **你**：fork → 跑一次 Actions → 把 `build.log` 发我；并准备一块试验板、ST-Link（可选但强烈建议）。
- **我**：按 `build.log` 逐条修驱动层、校准寄存器宏、调链接脚本，直到编译通过产出两个 hex；再根据你上板测试的现象继续调。
- **不承诺**：可飞固件、成功周期、或 512KB 一定装得下。这是实验性 MCU 系列移植，官方维护者明确表示目前无人做过。

---

## 8. 参考

- INAV `maintenance-10.x`（9.1/10.x 构建系统、`dma_at32f43x.c` 的 DMAMUX 模型、`config_streamer_stm32f7.c`）
- Betaflight `BETAFPVG473` / `src/platform/STM32` G4 平台实现、`cmake/stm32g4.cmake`
- 你的实测配置：`version / status / resource / diff all`（STM32G474、HSI 无晶振、I2C=PA13/PA14）
- 评估文档：`INAV_STM32G473_移植评估.md`、`INAV_G474_实测配置评估_修正版.md`（工作区根目录）
