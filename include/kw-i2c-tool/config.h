#pragma once
#include <cstdint>
#include <array>

// 全局配置常量：总线号、地址、魔法序列、flash 范围等，集中在这里，便于修改。
namespace cfg {

// ---- I2C 总线 ----
#ifdef _WIN32
inline constexpr int kI2cBus = 0;   // Windows: JooIee 设备序号，默认第 0 个（--bus <n> 覆盖）
#else
inline constexpr int kI2cBus = 1;   // Linux: /dev/i2c-1，默认总线 1（--bus <n> 覆盖）
#endif

// ---- 传感器正常工作 ----
inline constexpr uint8_t kSensorAddr = 0x20;  // 正常从机地址(7bit)

// ---- 进入模式魔法序列（首字节=寄存器地址，后续=数据）----
// 进入标定模式：写寄存器 0x25（进 bootloader 的必需前置步骤）
inline constexpr uint8_t kCalibrationReg = 0x25;
inline constexpr std::array<uint8_t, 4> kCalibrationMagic{0x55, 0xAA, 0x0D, 0x0A};

// 进入 bootloader：写寄存器 0x60
inline constexpr uint8_t kBootloaderReg = 0x60;
inline constexpr std::array<uint8_t, 4> kBootloaderMagic{0xC2, 0xAA, 0x0D, 0x0A};

// ---- ROM bootloader (AN4221) ----
inline constexpr uint8_t kBootloaderAddr = 0x64;  // bootloader 7bit 地址（写 0xC8 / 读 0xC9）

// ---- 退出 bootloader（回正常模式）----
// 仍在 bootloader(0x64) 时，写 FLASH_OPTR 的 nBOOT0 位为 0，使下次复位/上电从主 flash 启动。
inline constexpr uint32_t kOptrAddr  = 0x1FFF7800;  // FLASH_OPTR 选项字节地址
inline constexpr uint32_t kNBoot0Bit = 26;          // nBOOT0 位（反逻辑：1=从主flash启动，0=bootloader）

// ---- Flash ----
inline constexpr uint32_t kFlashBase = 0x08000000;
inline constexpr uint32_t kFlashSize = 32 * 1024;      // STM32C011F6U6 = 32KB
inline constexpr uint32_t kFlashPageSize = 2 * 1024;   // 页大小 2KB
inline constexpr uint32_t kFirmwarePages = 12;         // 只擦前 12 页(24KB)，保留后续页的标定数据

} // namespace cfg
