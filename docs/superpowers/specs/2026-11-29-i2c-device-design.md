# i2c-tool 类库化设计（I2CDevice / I2CSensor / UtilsI2C）

日期：2026-11-29
状态：待评审
背景：把现有单设备 I2C 固件升级工具重构为类库，支持多设备批量升级。

## 目标

1. 抽象出 `I2CDevice` 基类，封装「总线 + 地址 + 传输」。
2. `I2CSensor` 继承 `I2CDevice`，提供传感器语义接口。
3. `UtilsI2C::scan()` 枚举所有总线并扫描地址，返回设备列表。
4. 并发模型：**一条总线占一个线程**；同一总线上的多台设备在该线程内顺序处理。

## 类结构

```
I2CDevice                        基类（具体类，无纯虚接口；有虚析构）
├─ 成员: bus_(int), addr_(uint8_t), 传输句柄(fd/handle)
├─ 构造: I2CDevice(int bus, uint8_t addr)
├─ 虚析构: virtual ~I2CDevice() = default;
├─ 方法: open/close/isOpen
│        read/write/readRegister/writeRegister      (用 addr_)
│        readAt/writeAt                             (显式地址，供 bootloader 0x64)
└─ 吸收原 I2cDev 的传输实现

I2CSensor : I2CDevice            传感器语义
├─ 构造: I2CSensor(int bus, uint8_t addr, int frameDelayUs = 默认)
├─ info()        → SensorInfo
├─ readValue()   → ForceReading
├─ upgrade(const UpgradeContext&)      → bool（被中断返回 false，设备留在 bootloader）
├─ upgradeAtBootloader(const UpgradeContext&) → bool（设备已在 bootloader 时直接烧）
├─ static formatForce(...)           (保留原 SensorProtocol::formatForce)
└─ 内部组合 Stm32Bootloader + 传感器寄存器读逻辑

UtilsI2C                          全 static
└─ scan() → std::vector<std::shared_ptr<I2CDevice>>
     = 枚举所有总线 → 每根总线扫 0x08~0x77 → ACK 即构造 I2CSensor
     （暂不判断传感器类型，所有响应设备视为传感器）
```

## 各类职责与签名

### I2CDevice

- **职责**：持有总线与设备地址，封装底层 I2C 传输。由原 `I2cDev` 升级而来，地址从「运行时 `setAddress`」改为「构造期绑定 `addr_`」。
- **构造**：`I2CDevice(int bus, uint8_t addr)` —— 总线与地址在构造时确定。
- **虚析构**：`virtual ~I2CDevice() = default;` —— 保证 `shared_ptr<I2CDevice>` 能正确析构 `I2CSensor`。
- **方法**：
  - `void open()` / `void close()` / `bool isOpen() const`
  - `void write(const std::vector<uint8_t>&)` —— 发到 `addr_`
  - `std::vector<uint8_t> read(size_t n)` —— 从 `addr_` 读
  - `std::vector<uint8_t> readRegister(uint8_t reg, size_t n)` —— `addr_` 的寄存器读
  - `void writeRegister(uint8_t reg, const std::vector<uint8_t>&)` —— `addr_` 的寄存器写
  - `std::vector<uint8_t> readAt(uint8_t addr, size_t n)` / `void writeAt(uint8_t addr, const std::vector<uint8_t>&)` —— 显式地址读写，供 bootloader（0x64）阶段使用，避免改动设备身份 `addr_`
- **传输实现**：沿用原 `i2c_dev` 的地址/事务逻辑，仅把「可变 addr」改为「成员默认 + 显式地址重载」。平台实现拆成 `i2c_device_win.cpp`（jtool）/ `i2c_device_linux.cpp`（I2C_RDWR），各自用 `#ifdef` 守卫，跨平台编译为空。

### I2CSensor

- **职责**：传感器的业务语义接口。继承 `I2CDevice`，获得传输与地址。
- **构造**：`I2CSensor(int bus, uint8_t addr, int frameDelayUs = cfg::kFrameDelayMs * 1000)`。`frameDelayUs` 用于 bootloader 帧间延时，默认取自 `config.h`。
- **方法**：
  - `SensorInfo info()` —— 读硬/软版本、状态、小数点、单位、从机地址。
  - `ForceReading readValue()` —— 读力值。
  - `bool upgrade(const UpgradeContext&)` —— 完整升级：范围校验 → 标定 → 进 bootloader → 握手 → 擦 12 页 → 写 → 读回校验 → 退出（nBOOT0=1）。失败抛异常；`ctx.stop_token` 被请求停止时返回 `false` 并留在 bootloader（正常操作，不抛异常）；写入过程回调 `ctx.process_callback(done,total)`。
  - `bool upgradeAtBootloader(const UpgradeContext&)` —— 跳过标定/进 bootloader，直接以 0x64 烧录（保留现有 `upgrade-at-64` 命令能力）。
  - `struct UpgradeContext { FlashImage image; std::function<void(size_t,size_t)> process_callback; std::stop_token stop_token; }` —— 升级入参。
  - `static std::string formatForce(int32_t raw, uint8_t dp, uint8_t unit)` —— 保留原 `SensorProtocol::formatForce`。
- **内部组合**：
  - `Stm32Bootloader`（改为依赖 `I2CDevice&` + 显式地址 0x64，不再依赖 `cfg::kSensorAddr`）。
  - 传感器寄存器读逻辑由原 `SensorProtocol` 折叠进来（`addr_` 即设备正常地址）。
- **bootloader 地址 0x64**：固定常量，属升级实现细节，不进 `I2CDevice`。

### UtilsI2C

- **职责**：I2C 工具函数，全 static。
- **方法**：`static std::vector<std::shared_ptr<I2CDevice>> scan();`
- **逻辑**：
  1. 枚举所有总线：Windows 用 `DevicesScan`（设备序号 0..N-1）；Linux 枚举 `/dev/i2c-*`（总线号）。
  2. 对每根总线扫地址 `0x08~0x77`（跳过保留段 `0x00~0x07`、`0x78~0x7F`）。
  3. 每个 ACK 的地址构造一个 `I2CSensor(bus, addr)`。
  4. **暂不识别传感器类型**（不读版本寄存器二次确认），所有响应设备默认视为传感器；识别接口后续再加。
- **返回**：基类指针 `shared_ptr<I2CDevice>`，实际元素为 `I2CSensor`；调用方用 `std::static_pointer_cast<I2CSensor>` 获取语义接口。
- **探测方式**：对地址做 1 字节写/读，按 NACK 判定存在与否（Linux 靠 errno、Windows 靠 `ErrFailACK=64`）。

## 数据结构

```cpp
struct SensorInfo {
    uint16_t hwVersion;      // 0x0C-0x0D，小端
    uint16_t swVersion;      // 0x0E-0x0F，小端
    uint8_t  status;         // 0x04
    uint8_t  decimalPoint;   // 0x06
    uint8_t  unit;           // 0x07（0=kg,1=g,2=N）
    uint8_t  slaveAddress;   // 0x21
};

struct ForceReading {
    int32_t raw;             // 力值原始值（大端有符号）
    uint8_t  decimalPoint;
    uint8_t  unit;
    std::string formatted;   // 经 formatForce 格式化后的字符串
};
```

类库只返回数据、不打印；格式化输出留给 CLI 层（现 `main.cpp` 的打印逻辑改为「取结构体 → 打印」）。

## 数据流

### upgrade 流程（I2CSensor::upgrade）

```
FlashImage（调用方已解析）
  → 范围校验（只允许前 12 页，保护标定数据）
  → 标定(0x25 魔法) + 进 bootloader(0x60 魔法)，走 addr_（原 SensorProtocol 逻辑，已折叠进 I2CSensor）
  → 切换 Stm32Bootloader（走 readAt/writeAt 0x64）
  → 握手 getPid
  → erasePages(12)
  → 分块 writeMemory(256B，4 字节对齐补 0xFF)
  → 分块 readMemory 读回比对
  → exitBootloader（写 OPTR nBOOT0=1，不等待 ACK）
```

### info / readValue 流程

均走 `addr_` 的寄存器读，组合事务（写寄存器地址 + 重复起始 + 读）。

### scan 流程

```
枚举总线 → 对每根总线临时 open → 扫 0x08~0x77 → 收集 ACK 地址 → 关闭临时传输
→ 对每个地址构造 I2CSensor（各自 open 总线）
```

## 错误处理

- 沿用 `std::runtime_error` 异常；`upgrade()` 任一步失败即抛出。
- 线程场景下异常各自抛出，由编排层（调用方/CLI）收集。

## 并发模型（v1 范围）

- 库内只提供阻塞式 `upgrade()`，**不内置线程池**。
- 「一总线一线程」由调用方/CLI 编排：按总线分组，每根总线一个线程，总线内多设备顺序执行。
- `I2CDevice`/`I2CSensor` 设计为自包含（各自 open、无共享可变状态），天然可用于上述线程模型。

## 关键决策（已确认）

1. 传输层吸收进 `I2CDevice`（原 `I2cDev` 移除）。
2. 每个设备**各自 open 总线**（Linux 多次 open `/dev/i2c-N` 合法；Windows JI2C 双开待实测，有问题再改）。
3. `virtual ~I2CDevice() = default;`，`scan()` 返回 `shared_ptr<I2CDevice>`。
4. `scan()` 暂不判断传感器类型，所有 ACK 地址都当传感器（识别逻辑后补）。
5. bootloader 地址 0x64 为固定常量，不进 `I2CDevice`。
6. `info()`/`readValue()` 返回结构体，不打印。
7. `upgrade()` 收 `FlashImage&`，hex 解析一次喂多台。
8. 错误用异常。

## 风险 / 待验证

- **Windows JI2C `DevOpen` 同一适配器双开**是否可行（各自 open 模式下，同总线多设备会各自 `DevOpen`）。实测若失败，需改为「同总线共享句柄」。
- `scan()` 会把 bootloader 模式（0x64）的设备也当成 `addr=0x64` 的传感器返回（暂接受，识别逻辑后补）。

## 文件变更

| 文件 | 动作 |
|------|------|
| `include/kw-i2c-tool/i2c_device.h` / `src/i2c_device.cpp` / `src/i2c_device_win.cpp` / `src/i2c_device_linux.cpp` | 新增（吸收 `i2c_dev`；平台拆 `_win`/`_linux`，各自 `#ifdef` 守卫） |
| `include/kw-i2c-tool/i2c_sensor.h` / `src/i2c_sensor.cpp` | 新增（吸收 `sensor_protocol`） |
| `include/kw-i2c-tool/utils_i2c.h` / `src/utils_i2c.cpp` | 新增 |
| `include/kw-i2c-tool/sleep.h` | 移除（延时直接调 `std::this_thread::sleep_for`，不封装） |
| `test/console.h` / `test/console.cpp` / `test/console_win.cpp` / `test/console_linux.cpp` | 移到 `test/`（应用层，仅 CLI 用），平台拆 `_win`/`_linux`、各自 `#ifdef` 守卫 |
| `include/kw-i2c-tool/i2c_dev.h` / `src/i2c_dev.cpp` | 移除 |
| `include/kw-i2c-tool/sensor_protocol.h` / `src/sensor_protocol.cpp` | 移除 |
| `include/kw-i2c-tool/stm32_bootloader.h` / `src/stm32_bootloader.cpp` | 保留，改为依赖 `I2CDevice` + 显式地址 0x64 |
| `intel_hex` / `crc8` / `config` | 保留不变 |
| `test/main.cpp`（CLI） | 更新：改用新类；打印逻辑改为取结构体后格式化；新增 `scan` 命令 |

## 非目标（本次不做）

- 传感器类型识别（scan 二次确认）。
- 库内线程池 / 批量编排器。
- 同总线共享句柄优化。
