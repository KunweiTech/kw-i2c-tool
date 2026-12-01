# i2c-tool 项目总结（ai-memory）

## 项目概述
通过 I2C 升级传感器固件的工具，双平台：
- **Linux**：树莓派（aarch64，交叉编译），走 `/dev/i2c-N` + `I2C_RDWR`。
- **Windows**：MSVC 本机构建，走 JooIee JI2C USB I2C 适配器（jtool.dll）。

传感器芯片 **STM32C011F6U6**（32KB flash，页 2KB）。
固件文件：`K0HB231610_BD_nBoot0.hex`（Intel HEX，约 24KB）。
**状态：Linux + Windows 升级全流程均已跑通。**

## 传感器正常协议（从机地址 0x20）
- 寄存器映射见《TS-I2C-400K-CRC-BD command.pdf》。
- **CRC-8/SAE-J1850**：poly 0x1D，init 0xFF，xorout 0xFF，无反转。
- **读寄存器必须用「写寄存器地址 + 重复起始 + 读」的组合事务**（一次 I2C_RDWR），不能分开两个事务（否则读回全 0xFF）。
- 读：力值 00-03H（大端有符号）、状态 04H、小数点 06H、单位 07H、硬版本 0C-0DH（小端，0x4101='A'+01）、软版本 0E-0FH（小端）、从机地址 21H。
- 写参数：14H(功能码)+15H(0xAA)+16H(寄存器)+17H(内容)+18H(CRC)。

## 进 bootloader 流程（魔法序列，PDF 未记录）
1. 写寄存器 **0x25** [0x55,0xAA,0x0D,0x0A] → 标定模式（必需前置）。
2. 写寄存器 **0x60** [0xC2,0xAA,0x0D,0x0A] → 进 ROM bootloader（nBOOT0 置 0 + 复位）。

## ROM bootloader（地址 0x64，AN4221 I2C 协议）
- 7bit 地址 **0x64**，ACK=0x79 / NACK=0x1F / BUSY=0x76。
- 命令帧 = 操作码 + 按位取反；内存类命令后跟 4 字节地址(MSB)+XOR 校验。
- **读 ACK 前需要帧间延时**（`frameMs`，默认 10ms，实测 5ms 略不稳）。
- **读响应要一次性读完**，读完数据后还要**单独读掉末尾 ACK**（否则 bootloader 卡住拉低 SCL，下个命令写超时）。

### 各命令正确格式（都是踩坑后确认的）
- **Get ID (0x02)**：`[02 fd]` → ACK → 读 3 字节(N=1 + PID 2字节) → 读末尾 ACK。PID=0x0443。
- **Erase (0x44)**：`[44 bb]` → ACK → `[N_hi N_lo 校验]`（页数-1，2字节MSB，校验=hi^lo）→ ACK → `[页号列表(每页2字节MSB) + 校验]` → ACK。
- **Write Memory (0x31)**：`[31 ce]` → ACK → `[地址4字节+校验]` → ACK → `[N 数据 校验]` → ACK。
- **Read Memory (0x11)**：`[11 ee]` → ACK → `[地址4字节+校验]` → ACK → `[N ~N]`（N=字节数-1，**补码**）→ ACK → 读 N+1 字节。
- **退出 bootloader**：写 FLASH_OPTR(0x1FFF7800)，**置 nBOOT0(bit26)=1**（反逻辑：1=主flash，0=bootloader），写 8 字节(value + ~value)。**写完 OPTR 会触发芯片复位，bootloader 不再回 ACK**（`writeMemory` 需 `awaitAck=false`，不能等 ACK）。然后**重新上电**。

## 关键经验（重要！）
- **真正的根因是 legacy read()/write() 系统调用**，不是时钟拉伸。换成 **I2C_RDWR** 后，硬件 I2C（总线1）和 bit-bang（总线3）都能正常工作。
- 早期"时钟拉伸"的判断是误诊：Pi5 的 designware I2C 本身没问题，legacy 系统调用 + 缺延时 + 协议错误才是元凶。
- **已确认：Pi5 总线1（硬件 I2C）上 upgrade/info/read-force 全部正常，不需要 bit-bang。**
- （Bermuda 参考：若真遇到 BCM2835(Pi3/4) 时钟拉伸 bug，可用 i2c-gpio bit-bang 兜底：
  `dtoverlay=i2c-gpio,bus=3,i2c_gpio_sda=17,i2c_gpio_scl=27,i2c_gpio_delay_us=5`）

## 命令（kw-i2c-tool）
```
upgrade <hex>          完整升级：标定→bootloader→擦12页→写→校验→退出（--boot-addr 设定时直接烧录）
info                   读版本/状态（忽略 --boot-addr）
read-force             读力值（忽略 --boot-addr）
scan                   扫描指定地址（传感器/bootloader）
self-test / help
```
全局参数：`--bus <n>`（Linux 默认 1=总线号；Windows 默认 0=设备序号）、`--addr`（传感器地址，默认 0x20）、`--boot-addr`（bootloader 地址，默认 0x64，显式设定则 upgrade 直烧）、时序参数 `--frame-delay-ms/--boot-delay-ms/--fail-interval-ms/--busy-interval-ms/--retry-count`（默认 10/300/5/20/20）、`-v`（调试日志）。

## 构建
- **Linux 交叉编译**：Linux host 下 CMakeLists 自动指向 `toolchain-aarch64-raspi5.cmake`（sysroot=~/rpi5-sysroot），另有 raspi4b 版本。
- **Windows 本机构建**：MSVC 2022 + Ninja。必须给 MSVC 加 `/utf-8`（源码是 UTF-8 中文注释，否则被按 GBK 误读 → `#if/#endif 不匹配`）。
- 产物：`_bin-aarch64-debug/`（Windows 下沿用同名目录），Windows 自动拷 `jtool.dll` 到输出目录。
- JI2C SDK 在 `kw-3rd-libs/jooiee-i2c/`（jtool.h/.lib/.dll）。

## 代码结构
- 头文件在 `include/kw-i2c-tool/`，源文件在 `src/`，可执行入口在 `test/main.cpp`。
- 类层次（已类库化，支持多设备；并发模型「一条总线一个线程」）：
  - `I2CDevice`：基类，持有「总线+地址+传输句柄」，虚析构、无纯虚接口（吸收原 `i2c_dev`）。地址构造期绑定，另有 `readAt/writeAt` 显式地址读写（供 bootloader 0x64）。
  - `I2CSensor : I2CDevice`：传感器语义接口 `info()`/`readValue()`/`upgrade(ctx)` + `inBootloader()`，构造参数 `(bus, addr, bootAddr)`（bootloader 地址可配，默认 0x64），返回 `SensorInfo`/`ForceReading` 结构体（类库不打印）。`upgrade()` 自动判断 `inBootloader()`（地址==bootloader 地址）跳过标定/进 bootloader，直接走 bootloader 通道。
  - `I2CSensorProtocol`（`protocol.h/.cpp`）：传感器协议特有的格式化/解释（纯静态、无状态），GUI/CLI/库共用——`formatHwVersion`/`formatSwVersion`/`unitName`/`formatForceValue`/`formatForce`。`I2CSensor::readValue()` 内部也用它。
  - `UpgradeContext{image, process_callback, stop_token, bootMs, frameMs, failMs, busyMs, retryN}`：升级入参。`process_callback(step, done, total)` 回报阶段与进度（`UpgradeStep` 枚举：进入标定/进入 bootloader/握手/擦除/写入/检查中/退出 bootloader，其中写入、检查中有字节进度；可空）；`stop_token` 可中断升级（被中断 `upgrade()` 返回 `false`、设备留在 bootloader，**不抛异常**）。时序参数（毫秒）：`bootMs`=进 bootloader 后等待(300)、`frameMs`=帧间延时(10)、`failMs`=读失败重试间隔(5)、`busyMs`=BUSY 重试间隔(20)、`retryN`=读重试次数(20)。`upgradeStepName()` 返回阶段中文名。
  - `UtilsI2C`：全 static，`scan(addrs, bootAddr)` 只探测指定地址（不扫全总线），返回 `std::shared_ptr<I2CDevice>`（实为 I2CSensor，未 open）。
- 平台实现拆成 `_win.cpp` / `_linux.cpp` 两个文件，各自用 `#ifdef _WIN32` / `#ifndef _WIN32` 守卫整个文件（跨平台编译为空，故 CMake 可 GLOB 全部）：
  - `i2c_device.cpp`(公共) / `i2c_device_win.cpp`(jtool) / `i2c_device_linux.cpp`(I2C_RDWR)
  - `console` 在 `test/`（应用层，仅 CLI 用）：`console.h` / `console.cpp`(公共) / `console_win.cpp` / `console_linux.cpp`
  - `config.h`：常量（总线/地址/魔法序列/flash/nBOOT0位）；`kI2cBus` 默认 Windows=0/Linux=1。（时序参数已移到 `UpgradeContext`）
  - `crc8` / `intel_hex` / `stm32_bootloader` / `protocol`：纯逻辑，两边共用。
- 地址归属：正常地址是 `I2CDevice` 成员；bootloader 地址是 `I2CSensor` 的 `bootAddr_`（默认 `0x64`），`Stm32Bootloader` 用它显式寻址，不改动设备身份地址。
- 每个 `I2CDevice` 各自 `open()` 总线（同总线多设备 = 多句柄）；「一总线一线程」由调用方保证。CMakeLists 用 `file(GLOB)` 收集 `src/*.cpp`（新增/删除 .cpp 无需改 CMake）。

## Windows 版要点（JooIee JI2C 适配器）
- jtool.h 是 **C ABI** 且无 `extern "C"` 保护，C++ 里必须 `extern "C" { #include "jtool.h" }`，否则链接失败。
- jtool 的 `slave_addr` 是 **8bit 写地址 = 7bit 地址左移 1 位**（读写位 SDK 自动处理）。项目内统一 7bit，传 jtool 前左移（`i2c_device_win.cpp` 的 `jtoolAddr()`）。验证：`jtool.exe i2cread 0x40 0x0C 2` → `01 41`（硬版本 0x4101）。
- `DevicesScan` 返回 `"JTool-I2C (SN:xxx) (ID:0)"`（多台用 `\r\n` 分隔）；**多设备时各台 ID 默认都是 0、不唯一**，必须按 SN 区分。`DevOpen(dev_i2c, Sn, Id)` 按 SN 匹配，但**对首台设备偶发失效（SDK bug）**；`DevOpen(dev_i2c, nullptr, 0)`（Id=0）能确定性打开首台。当前策略：解析 SN → 按 SN 打开 → 失败回退 `DevOpen(nullptr, bus_)`。`error=64` = `ErrFailACK`（从机 NACK，多为地址格式/供电/接线问题）。
- 输出编码：源码 UTF-8，控制台可能是 GBK(936)；`console.h` 运行时用 `GetConsoleOutputCP()` 判断转码。

## 最终结论
- 升级全流程跑通：标定→bootloader→擦12页→写24KB→校验→退出(nBOOT0=1)→上电→0x20 正常。
- info 读版本：硬件 A01、软件 1.0.0.1，力值/单位/状态均正确。
- **Pi5 硬件 I2C（总线1，GPIO2/3）上 upgrade/info/read-force 全部正常**，无需 bit-bang。
- **Windows（JooIee JI2C 适配器）上 upgrade/info/read-force 也已跑通**。
- 代码已提交。
