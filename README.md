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
| 时钟树 / DMA / Flash 写入 / ADC / USB / IO / Timer | ✅ 编译链接通过 | HSI16→PLL 144MHz SYSCLK；USB 用 HSI48 + CRS(USB SOF) 校准并明确选择 `CLK48SEL=HSI48`；DMAMUX、ADC345、HAL PCD USB、12 定时器表 |
| 固件体积 | ✅ 442452 B / 496 KB（87.11%） | `-Os`；RAM 87232 B / 96 KB（88.74%），CCM 12780 B（栈+fastram） |
| **两个可刷 `.hex`** | ✅ **已产出 USB 时钟修复版**（run#22，9.1.0） | 使用 `BETAFPVG473_INAV9.1.0_{ELRS-CRSF,DJI-SBUS}_r22_usb48_flat.hex`，各 458836 B 映像（0x08000000–0x08070053），0 地址空洞。run#17–#21 的旧版 USB 均不枚举，已停用 |
| **硬件实飞验证** | 🔴 未做 | 需要你在试验板上刷机验证 USB COM 口、传感器识别与首飞（见第 8 节） |

**历史**：run#1–#13 是逐层打通的过程（配置 → 编译 → 链接 → 体积），run#15–#22 是切到 INAV 9.1.0 正式 tag 后修启动与 USB 枚举的过程，完整记录见 5.1。当前状态是「**能编出按 BF 同板时钟方案配置 USB 的固件**」，仍不等于「能飞」——COM 口枚举、传感器识别和飞行都要靠上板验证。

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
| **run#11** | **链接阶段**（首次走完全部 547 个目标文件），7 类未定义符号 | ① `IOConfigGPIO`/`IOConfigGPIOAF`（56 次）——`io.c` 里这两段只在 `#if defined(STM32F7) \|\| defined(STM32H7)` 下编译，G4 被排除；② `SystemCoreClock`/`AHBPrescTable`/`APBPrescTable`（52 次）——ST 的 CMSIS 模板 `system_stm32g4xx.c` 不在编译清单里；③ `_isr_vector_table_base`——我自己在 system 文件里少写了一个 `isr_` 前缀；④ `_init`——`-nostartfiles` 下没有 `crti.o`，而我在 startup 里恢复了 `bl __libc_init_array` | **已修**：`patch_common_headers.sh` 给 io.c 补 G4 分支；`target/system_stm32g4xx.c` 定义三个 CMSIS 符号并把 `SystemCoreClock` 同步为 144MHz；向量表符号改成链接脚本里的 `isr_vector_table_base`；`bl __libc_init_array` 重新注释掉（INAV 官方 F4/F7/H7 启动文件都不调用它） |
| **run#12** | 编译期 12 个错误，全部同一个根因 | `rcc.h:33: 'RCC_AHB1ENR_GPIOAEN' undeclared; did you mean 'RCC_AHB2ENR_GPIOAEN'` —— 我把 G4 的 `ioPortDefs[]` 直接并进了 F7 分支，而 **G4 的 GPIO 时钟挂在 AHB2**，AHB1 的 bit0..5 是 DMA1/DMA2/DMAMUX | **已修**：io.c 单独给 G4 写一段 `ioPortDefs[]`，用 `RCC_AHB2(GPIOx)`；`rcc.c` 里 `RCC_ClockCmd` 早就实现了 `RCC_AHB2 → RCC->AHB2ENR` 分支，所以只需换 tag |
| **run#13** | **链接通过，只差体积**：`region 'FLASH1' overflowed by 64128 bytes` | `.text` 需要 563840 字节，可用只有 488K。`-O2` 下 G4 HAL + INAV 导航栈装不进 512KB；另外我把向量表区留了 16K（实际只用 480 字节） | **处理**：① `OPTIMIZATION` 改 `-Os`（与 INAV 官方 512KB 目标一致）；② 链接脚本把向量表区压到 8K、config 挪到 `0x08002000`、FLASH1 增到 496K（多出 8K） |
| **run#14** | **✅ 绿勾：两个 hex 产出** | 上一轮 64128 字节的体积缺口 | `-Os` + 向量表区 16K→8K（FLASH1 488K→496K）。结果：FLASH1 443572 B / 496 KB = **87.3%**，RAM 86896 B / 96 KB = 88.4%，CCM 13308 B。`objcopy --set-start 0x08000000` 生成两个 hex，映像范围 0x08000000–0x080704B3（459956 B），两变体 md5 不同（变体宏生效） |
| **run#15** | 切到 9.1.0 正式 tag 后，配置通过、生成 settings 失败 | `settings.rb` 编译类型探测文件时 `stm32g4xx.h: No such file or directory`。9.1.0 的 `target_stm32()` 只识别 `INCLUDE_DIRECTORIES`，不识别 10.x 的 `SYSTEM_INCLUDE_DIRECTORIES` | **已修**：`cmake/stm32g4.cmake` 改用 `INCLUDE_DIRECTORIES ${STM32G4_INCLUDE_DIRS}`（同时兼容 9.1.0 与 10.x） |
| **run#16** | 进入 393 个目标文件编译，只剩 2 个根因 | `USBD_LL_Transmit` / `USBD_LL_PrepareReceive` 的 `size` 参数冲突：9.1.0 配套 USB 库声明为 `uint16_t`，我们按 10.x 写成 `uint32_t` | **已修**：两个回调签名改为 `uint16_t`（HAL_PCD 接口仍接收 `uint32_t`，隐式提升） |
| **run#17** | **✅ 绿勾：9.1.0 两个 hex 产出** | 上一轮 USB 签名冲突 | 两个变体各 393/393 通过；FLASH1 442756 B / 496 KB（87.17%），RAM 87232 B / 96 KB（88.74%），CCM 12780 B。原 hex 27716 条记录、0 校验和错误、范围 0x08000000–0x08070183（459140 B）、`SP=0x20020000`、`Reset=0x08059D81`。另生成无空洞 `_flat.hex`（28706 条、0 校验错误、与原 hex 逐字节一致）。**该版烧录成功但无 USB，已由 run#18 修复启动死等** |
| **run#18** | **✅ 绿勾：去掉启动期 HAL tick 依赖** | run#17 烧录成功、重新上电无 COM 口。根因：`SystemInit()` 在 `main()` 前调用 `HAL_RCC_OscConfig()` / `HAL_RCC_ClockConfig()`，依赖 `HAL_GetTick()` 超时，但此时 SysTick 未启动，PLL 等待死循环 | **已修**：改为纯 CMSIS 寄存器配置 HSI16→PLL 144MHz，用本地忙等超时，不再调用 HAL RCC API。后续静态复核又发现并补齐 G4 的 PLL 输出使能位，见 run#20 |
| **run#19** | **✅ 绿勾：修正 SYSCLK 状态等待** | G4 的 `SWS` 是两位状态码（HSI=01/HSE=10/PLL=11），不能像 RDY 位一样只判断非零，否则可能在尚未切到 PLL 时提前返回 | **已修**：等待函数改为精确比较 `(CFGR & SWS) == SWS_PLL` |
| **run#20** | **✅ 绿勾：启动时钟修复版** | 继续核对 RM0440/CMSIS 发现手写 PLLCFGR 缺少 `PLLQEN` 和 `PLLREN`；缺少它们时 PLL 即使锁定，PLLQ/PLLR 也不会有输出。另补上从 ROM DFU 跳转时先切 HSI、等 SWS、关闭旧 PLL 的安全序列 | **已修**：PLLCFGR 显式设置 `PLLQEN \| PLLREN`，并安全重配时钟。两个变体各 393/393 通过；FLASH1 442324 B / 496 KB（87.09%），映像 458708 B，`SP=0x20020000`、`Reset=0x08059BE1`；flat hex 28678 条、0 校验错误、0 空洞。**实测仍无 COM 口，见 run#21/#22** |
| **run#21** | **✅ 绿勾：LED 启动诊断版** | run#20 仍不枚举 USB。为区分「没进 main」与「USB 初始化失败」，在 SystemInit/INAV init/USB 前后注入 5 段 LED 阶段码 | 视频逐帧分析：上电后绿灯持续约 1 Hz 周期闪烁、蓝灯随后常亮，说明复位向量、SystemInit 与应用循环都在跑；两颗 LED 极性/复用使阶段码难以精确读数，但已排除「固件完全没启动」。FLASH1 442516 B / 496 KB（87.13%），映像 458900 B，`Reset=0x08059CA1` |
| **run#22** | **✅ 绿勾：按 BF 4.5.1 补齐 USB 48MHz 时钟** | 对照同板 BF 4.5.1：其 `SystemClock_Config()` 明确 `HSI48State=ON`、`UsbClockSelection=RCC_USBCLKSOURCE_HSI48` 并用 CRS 以 USB SOF 校准；我们此前只配了 PLLQ，既没开 HSI48，也没写 `RCC->CCIPR.CLK48SEL`，USB FS Device 实际拿不到有效 48MHz 时钟。另 PMA 地址按自己推算放在 0x40 起，未采用 BF 实测布局 | **已修**：`target/system_stm32g4xx.c` 开 HSI48、等待 HSI48RDY、清 `CLK48SEL` 选 HSI48、ADC12/345 选 SYSCLK、配置 CRS(USB SOF, RELOAD=47999, FELIM=34, TRIM=32)；`drivers/system_stm32g4xx.c` 关 UCPD dead-battery 下拉；`usbd_conf_stm32g4xx.c` 改用 BF 的 0x14/0x54/0x94/0xD4/0x114 PMA 布局；移除 run#21 LED 诊断以恢复正式启动。两个变体各 393/393 通过；FLASH1 442452 B / 496 KB（87.11%），映像 458836 B，`SP=0x20020000`、`Reset=0x08059C61`；flat hex 28687 条、0 校验错误、0 空洞 |

> 已核实：`target_stm32`（`cmake/stm32.cmake:349-350, 367`）确实把 `COMPILE_DEFINITIONS` 传给编译器；run#5 的编译命令行里同时出现了 `-DG4_RX_VARIANT_CRSF` / `-DG4_RX_VARIANT_SBUS`，说明 run#3 的修复生效、两个变体宏在编译期有效，两个 hex 会有真实差异。
>
> 关于 run#5 的另外两条 warning：`__FPU_PRESENT` 重定义来自 INAV 通用 `cortex-m4f.cmake`，官方 F4/F7 target 同样存在，无害；`settings.rb` 的 `resolve_types` 之所以抛错，本质是 `fatal error` 让 `test.cpp` 编译中断、没有输出类型诊断，而不是 warning 本身。补齐 `hal_conf.h` 后该步即可通过。

---

## 6. 关键技术与风险

- **容量**：512KB Flash。INAV 导航栈（定点/定高/返航 + GPS/MAG/BARO + O4 MSP DisplayPort）官方同级固件实测约 440–470KB，理论上塞得进；`common.h` 对 ≤512KB 目标已自动裁掉 MAVLink/Geozone 等大块。加 G4 HAL 开销后余量很紧，真溢出按「多余 RX 协议 → VTX 遥测 → 黑匣子」顺序裁。**以实际编译 size 为准**。
- **USB/VCP**：G4 是普通 USB FS Device（非 OTG），INAV 的 `vcpf4` 用不了，改走 HAL PCD；而且 USB 有独立 48MHz 时钟域，无晶振板必须按 BF 4.5.1 开 HSI48、选 `CLK48SEL=HSI48`、配置 CRS(USB SOF)，PMA 地址也采用 BF 实测布局。只配 PLLQ 不会让 USB 自动工作。
- **PC13 电机输出**：G4 上 PC13 只暴露互补(N)定时器通道，DShot 需验证 DMA 路径，必要时改 DShot bitbang。
- **刷机风险（务必遵守）**：
  1. 刷之前**先备份 Betaflight 的 `diff all`**；
  2. 3IN1 把 ESC 和接收机集成在同一板，时钟/PWM 配错可能**电机乱转或板子失联**；
  3. 首次上电与试飞**务必卸桨**，先用 ST-Link/DFU 确认能正常枚举 USB；
  4. 建议用**非主力板 + ST-Link** 做实验，不要用唯一一块能飞的机器冒险。

---

## 7. 下一步（我们的分工）

- **你**：刷 run#22 的 `_r22_usb48_flat.hex`，卸桨、只接 USB 上电，先确认电脑是否出现 COM 口；再把 `version` / `status` 和现象告知我。
- **我**：按现象继续调（若仍不枚举则用 ST-Link 查 USB 寄存器；枚举成功后调传感器识别、OSD、定点/定高/返航参数、DShot/电机方向）。
- **不承诺**：硬件一次成功。这是社区首个 G474 的 INAV 移植，编译通过 ≠ 能飞；但所有寄存器级差异已经逐条落地并有据可查（5.1）。

---

## 8. 刷机与首飞（拿到 hex 之后）

> ✅ **9.1.0 USB 48MHz 时钟修复版已交付（2026-12-08，CI run#22 成功）**：默认构建基准为 `9.1.0` tag，与 **INAV Configurator 9.1.1** 匹配。run#22 按同板 Betaflight 4.5.1 补齐 HSI48 + CRS(USB SOF) + `CLK48SEL=HSI48`，并改用 BF 实测 PMA 布局、关闭 UCPD dead-battery 下拉、移除启动 LED 诊断。两个变体各 442,452 B 代码 / 496 KB（87.11%），RAM 87,232 B / 96 KB（88.74%），CCM 12,780 B / 32 KB。
>
> - `BETAFPVG473_INAV9.1.0_ELRS-CRSF_r22_usb48_flat.hex` ← **只刷这个新版**
> - `BETAFPVG473_INAV9.1.0_DJI-SBUS_r22_usb48_flat.hex` ← **只刷这个新版**
>
> run#17–#21 的旧文件虽然能烧录，但 USB 均不枚举，**不要继续使用**。run#22 flat hex 单段连续、0 地址空洞；校验：27,697 条原始记录、0 校验和错误、映像 458,836 B、`SP=0x20020000`、`Reset=0x08059C61`。也提供原版 `.hex` 与供 CubeProgrammer / `dfu-util` 使用的 `.bin`。

**先备份**：Betaflight 连上后 `diff all` → 存文本，`resource list` 也存一份。刷了 INAV 之后 BF 配置就没了。

**选哪个 hex**

| 你的接收机 | 刷这个 |
|---|---|
| 板载 ELRS（走 UART3，CRSF） | `BETAFPVG473_INAV9.1.0_ELRS-CRSF_r22_usb48_flat.hex` |
| 大疆遥控器（走 UART1，SBUS） | `BETAFPVG473_INAV9.1.0_DJI-SBUS_r22_usb48_flat.hex` |

两个固件协议都编进去了，区别只在**默认** `serialrx_provider` 与串口用途；刷错也能在 CLI 里改回来。

**刷写方式**（按推荐顺序）

> ⚠️ **版本实情（2026-12-08 核实）**：官方目前**没有 INAV 10 正式版**：固件最新正式 release 是 **9.1.0**，配置器最新正式是 **9.1.1**，`10.0.0-rc1 / rc2` 只是预发布。之前从 `maintenance-10.x` 开发分支编出的 10.0.0 固件与 9.1.1 配置器大版本不匹配，已改为 **9.1.0 正式 tag 重编**；现在请直接用 **INAV Configurator 9.1.1**。

1. **STM32CubeProgrammer + USB DFU（最稳，推荐）**：安装过程会顺带装好 WinUSB 驱动；右上角模式选 `USB`，刷新后应看到 DFU 设备（设备管理器叫 `DFU in FS Mode`）→ Connect → `Open File` 选 `.hex`（或 `.bin`，起始地址 `0x08000000`）→ 勾 `Verify` → `Download`。ST 官方工具原生支持 G474 的 2KB 页 / 双 Bank。
2. **Zadig + INAV Configurator 9.1.1**：进 DFU 后用 Zadig（Options → List All Devices → `STM32 BOOTLOADER` → 装 **WinUSB**）；配置器右上角选 DFU、打开 **“无重启模式”**、勾 **“清空所有资料”** → “从本地电脑加载固件” 选 **`_flat.hex`** → “烧写固件”。
3. **ST-Link / SWD**：GND/3V3/SWDIO/SWCLK → CubeProgrammer 烧 hex，能读回、能救砖（但 INAV 跑起来后 I2C 占 PA13/PA14，见风险点 2）。
4. **BF 配置器**：`Load Firmware [Local]` 也能烧本地 hex；BF CLI 里输 `bl` 可直接重启进 DFU（INAV CLI 是 `dfu`），比按 BOOT 键可靠。

### 8.1 「烧录成功但无 COM 口」排查（run#17 → run#22）

**实测现象**：9.1.1 客户端显示烧录成功，重新上电无 COM 口、INAV 连不上；切回 Betaflight 能正常出现 COM 口。说明 DFU、USB 线、驱动和板子供电都正常，问题在 INAV 启动路径或 USB 外设配置。

**逐层结论**：

1. run#18–#20 修掉 pre-main 的 HAL tick 死等、SWS 状态判断和 PLLQ/PLLR 输出使能；但 run#20 实测仍无 COM 口。
2. run#21 LED 诊断视频逐帧分析：约 3.4s 起绿色 LED 周期闪烁，约 4.3s 起蓝色 LED 常亮且绿灯继续约 1Hz 闪烁。说明复位向量、SystemInit、INAV init 与后续循环都在执行，「CPU 完全没启动」可以排除；两颗 LED 的极性/复用使阶段码不能精确读数，但结论足够指向 USB 枚举。
3. 对照 Betaflight 4.5.1 的同板实现，找到真正遗漏：G4 USB 是独立 48MHz 时钟域，BF 明确开 `HSI48`、选 `RCC_USBCLKSOURCE_HSI48`（`RCC->CCIPR.CLK48SEL=00`）并配置 CRS 用 USB SOF 校准。我们此前只配置 PLLQ，既没开 HSI48，也没写时钟源选择；USB FS Device 无有效时钟，自然没有 D+/D- 枚举。

**run#22 修复**：`target/system_stm32g4xx.c` 开 HSI48 并等待就绪，清 `CLK48SEL`、把 ADC12/345 选到 SYSCLK，配置 CRS(USB SOF / RELOAD=47999 / FELIM=34 / TRIM=32)；`drivers/system_stm32g4xx.c` 关掉 UCPD dead-battery 下拉；`usbd_conf_stm32g4xx.c` 改用 BF 实测 PMA 布局 `0x14 / 0x54 / 0x94 / 0xD4 / 0x114`；同时移除诊断闪烁恢复正式启动。请只刷带 `_r22_usb48` 的文件。

**如果 run#22 仍无 COM 口，按顺序判断**：

1. 用 CubeProgrammer 连接 DFU，读 `0x08000000` 前 8 字节，应为 `61 9C 05 08 00 00 02 20`（Reset=`0x08059C61`、SP=`0x20020000`）。不一致说明写入的不是 run#22。
2. 若有 ST-Link，在 I2C 尚未占用 PA13/PA14 时暂停执行，检查 `RCC->CRRCR` 的 `HSI48RDY`、`RCC->CCIPR.CLK48SEL`、`RCC->APB1ENR1.USBEN` 与 `USB->CNTR`；这些决定 USB 是否有时钟并已启动。
3. 检查 USB 是否只接了 5V 没接 D+/D-；Betaflight 能枚举说明这一项通常没问题。
4. ROM bootloader 擦不掉，不会真变砖；按住 BOOT 仍能回 DFU。

**刷完后**：用 **INAV Configurator 9.1.1** 连接；`version` 第一行应是 `INAV 9.1.0 ... BETAFPVG473`。

### 8.2 run#21 诊断视频结论（已完成）

用户提供的 16.4 秒、30fps 上电视频已逐帧分析：约 3.4 秒起绿色 LED 出现周期性亮灭，约 4.3 秒起蓝色 LED 常亮、绿色继续约 1Hz 闪烁（亮 0.5s / 灭 0.5s），直到视频结束。两颗 LED 并非从头到尾静止常亮。

由此得到两个结论：

- 复位向量和 `SystemInit()` 已执行，CPU 已进入 INAV 应用代码并能持续运行；run#18 的「pre-main 死等」已被修复。
- 诊断版用 PC14/PC15 同时异或翻转，但板上两颗状态灯颜色/有效电平和后续 INAV LED 复用不同，闪烁次数不能可靠对应 1/2/3/4/5 阶段码；继续靠数灯只会误导。run#22 已移除该诊断，恢复正式启动。

run#21 仅为定位用途，产物已停用；它的校验数据保留在 5.1：两个变体各 393/393 通过，FLASH1 442516 B / 496 KB（87.13%），映像 458900 B，`SP=0x20020000`、`Reset=0x08059CA1`。

**首次上电要确认的**

```
# INAV CLI
version                # 第一行应显示 INAV 9.1.0 与 BETAFPVG473
status                 # 看 MCU 主频/传感器/循环时间
```

- `status` 里 `GYRO/ACC` 必须识别到 **ICM42605/42688P**；
- 有 `BARO`（SPL06/BMP280/DPS310 会自动探测）、`MAG`（QMC5883L）才说明 I2C（PA13/PA14）通了；
- GPS 接 UART2：`set gps_provider = UBLOX`；
- O4 天空端接 UART4：`set osd_displayport_device = MSP`，再把 MSP DisplayPort 指到 UART4 对应的序号（`set displayport_msp_serial = ...`，0 基编号请以 `serial` 命令列出的端口顺序为准），波特率 115200。

**风险点（再强调）**

1. **卸桨**上电；先用 `motor test` 小油门逐路确认转向与序号（S1 PB0/S2 PB1/S3 PB6/S4 PC13）。
2. I2C 挪到 **PA13/PA14 会占用 SWD**：一旦 INAV 启动并初始化 I2C1，ST-Link 就连不上了。要留调试口就先别接 I2C，或改用 DFU 刷写。
3. PC13 是 **TIM1_CH1N（互补通道）**，DShot 若异常先降到 `set motor_pwm_protocol = PWM`。
4. 3IN1 的 ESC 是板载的，刷 INAV **不会**动 ESC 固件；但也别在解锁状态下乱试。

---

## 9. 参考

- INAV `maintenance-10.x`（9.1/10.x 构建系统、`dma_at32f43x.c` 的 DMAMUX 模型、`config_streamer_stm32f7.c`）
- Betaflight `BETAFPVG473` / `src/platform/STM32` G4 平台实现、`cmake/stm32g4.cmake`
- 你的实测配置：`version / status / resource / diff all`（STM32G474、HSI 无晶振、I2C=PA13/PA14）
- 评估文档：`INAV_STM32G473_移植评估.md`、`INAV_G474_实测配置评估_修正版.md`（工作区根目录）
