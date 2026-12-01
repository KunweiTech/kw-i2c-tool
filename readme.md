# kw-i2c-tool

I2C 传感器固件升级工具。通过 I2C 总线给传感器（STM32C011F6U6）升级固件、读取信息和力值。

- **类库** `kw-i2c-lib`：`I2CDevice` / `I2CSensor` / `UtilsI2C` / `I2CSensorProtocol`，供 GUI 或自定义程序调用。
- **命令行工具** `kw-i2c-tool`：面向调试和脚本批量使用。

## 平台

| 平台 | I2C 传输 | 总线号 `--bus` |
|------|----------|----------------|
| Windows | JooIee JI2C USB 适配器（jtool.dll） | 设备序号（0 起，默认 0） |
| Linux（树莓派） | `/dev/i2c-N` + I2C_RDWR | 总线号 N（默认 1） |

传感器正常从机地址默认 `0x20`，ROM bootloader 地址 `0x64`。

## 构建

```bash
# Windows（MSVC 2022 + Ninja）
cmake -S . -B _cmake_build -G Ninja
cmake --build _cmake_build

# Linux（树莓派 aarch64 交叉编译，CMakeLists 自动使用 toolchain-aarch64-raspi5.cmake）
cmake -S . -B _cmake_build
cmake --build _cmake_build
```

产物：
- 库：`_lib-aarch64-debug/kw-i2c-lib.lib`（Windows）/ `.a`（Linux）
- 可执行：`_bin-aarch64-debug/kw-i2c-tool(.exe)`

## 命令行用法

```
kw-i2c-tool [全局选项] <命令> [参数]
```

### 命令

| 命令 | 说明 |
|------|------|
| `upgrade <file.hex>` | 固件升级：标定 → 进 bootloader → 擦除 → 写入 → 校验 → 退出 |
| `info` | 读取传感器信息（硬件/软件版本、状态、单位、从机地址） |
| `read-force` | 读取当前力值 |
| `scan` | 扫描指定的传感器地址 / bootloader 地址 |
| `self-test` | CRC-8 自测 |
| `help` | 显示帮助 |

### 全局选项

| 选项 | 说明 | 默认 |
|------|------|------|
| `--bus <n>` / `-b <n>` | I2C 总线号 | Windows 0 / Linux 1 |
| `--addr <hex>` | 传感器地址 | `0x20` |
| `--boot-addr <hex>` | bootloader 地址（显式设定则 upgrade 直接烧录） | `0x64` |
| `--frame-delay-ms <ms>` | 帧间延时 | `10` |
| `--boot-delay-ms <ms>` | 进 bootloader 后等待 | `300` |
| `--fail-interval-ms <ms>` | 读失败重试间隔 | `5` |
| `--busy-interval-ms <ms>` | BUSY 重试间隔 | `20` |
| `--retry-count <n>` | 读重试次数 | `20` |
| `-v` / `--verbose` | 打印 I2C 收发细节 | 关 |

### 示例

```bash
# 正常升级（传感器在 0x20，自动进 bootloader）
kw-i2c-tool upgrade K0HB231610_BD_nBoot0.hex

# 指定总线和传感器地址
kw-i2c-tool --bus 3 --addr 0x20 upgrade K0HB231610_BD_nBoot0.hex

# 传感器已在 bootloader，直接烧录（--boot-addr 显式设定）
kw-i2c-tool --boot-addr 0x64 upgrade K0HB231610_BD_nBoot0.hex

# 读取信息 / 力值
kw-i2c-tool info
kw-i2c-tool read-force

# 扫描（只探测 --addr 和 --boot-addr）
kw-i2c-tool scan

# 调试（打印所有 I2C 收发）
kw-i2c-tool -v upgrade K0HB231610_BD_nBoot0.hex
```

## 类库用法

```cpp
#include <kw-i2c-tool/i2c_sensor.h>
#include <kw-i2c-tool/intel_hex.h>

// 打开传感器（总线 1，正常地址 0x20，bootloader 地址 0x64）
I2CSensor sensor(1, 0x20);
sensor.open();

// 读取信息 / 力值
SensorInfo info = sensor.info();
ForceReading r = sensor.readValue();

// 升级
FlashImage img = parseIntelHex("fw.hex");
UpgradeContext ctx{img};
ctx.process_callback = [](UpgradeStep step, size_t done, size_t total) {
    // 回调：阶段 + 进度（写入/校验有字节进度）
};
bool done = sensor.upgrade(ctx);  // 返回 false = 被中断（设备留在 bootloader）
```

关键点：
- `UpgradeContext` 含升级时序参数（`bootMs`/`frameMs`/`failMs`/`busyMs`/`retryN`，均为毫秒，有默认值），可自定义。
- `upgrade()` 会判断设备地址：若等于 bootloader 地址则跳过标定、直接烧录。
- `UtilsI2C::scan(addrs, bootAddr)` 只探测指定地址；`addrs` 为空则扫全部 `0x08~0x77`。

## 注意事项

- 一台设备每次升级会「标定 → bootloader → 烧录 → 退出」，退出后需**重新上电**传感器才回到正常模式。
- 升级被中断时设备会**留在 bootloader（0x64）**，需用 `--boot-addr 0x64` 重新烧录恢复。
- 多设备时每个 USB 适配器各自是一条总线；同一条总线上的多个设备要串行操作。
