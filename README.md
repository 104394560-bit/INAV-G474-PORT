# INAV → STM32G474（BETAFPVG473 / Matrix 1S 3IN1）移植工程

> **一句话现状**：这是一套**可一键云端编译、可迭代**的移植工程骨架 + 第一批驱动代码，**不是刷上就能飞的成品固件**。两个 `.hex` 只有在云端编译通过并经过硬件验证之后才成立。请务必先读完底部的「风险与边界」。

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

**预期**：第一次 CI 大概率**编译失败**，输出几十条寄存器/类型/API 不匹配的错误。这是正常的、也是设计好的——它把「INAV 通用层 ↔ G4 硬件」的所有差异点一次性列全，我据此逐个补齐。没有这一步，任何"我写完了"都是假话。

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
