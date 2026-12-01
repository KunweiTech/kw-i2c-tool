#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <stop_token>
#include <string>
#include "kw-i2c-tool/i2c_device.h"
#include "kw-i2c-tool/intel_hex.h"
#include "kw-i2c-tool/config.h"

// 传感器信息（info() 返回，纯数据，不含打印）
struct SensorInfo {
    uint16_t hwVersion = 0xFFFF;  // 0x0C-0x0D，小端（如 0x4101 = 'A'+01）
    uint16_t swVersion = 0;       // 0x0E-0x0F，小端
    uint8_t  status = 0;          // 0x04
    uint8_t  decimalPoint = 0;    // 0x06
    uint8_t  unit = 0;            // 0x07（0=kg,1=g,2=N）
    uint8_t  slaveAddress = 0;    // 0x21
};

// 力值读数（readValue() 返回）
struct ForceReading {
    int32_t raw = 0;              // 力值原始值（00H-03H，大端有符号）
    uint8_t  decimalPoint = 0;
    uint8_t  unit = 0;
    std::string formatted;        // 经 I2CSensorProtocol::formatForce 格式化后的字符串
};

// 升级阶段
enum class UpgradeStep {
    EnterCalibration,   // 进入标定
    EnterBootloader,    // 进入 bootloader
    Handshake,          // 握手
    Erase,              // 擦除
    Write,              // 写入（done/total = 字节进度）
    Verify,             // 校验/检查（done/total = 字节进度）
    Exit,               // 退出 bootloader
};

// 升级阶段名称（供 UI / 日志显示）
const char* upgradeStepName(UpgradeStep step);

// 升级上下文：固件映像 + 进度回调 + 中断令牌 + 时序参数（毫秒）。
struct UpgradeContext {
    FlashImage image;                                              // 要烧录的固件（拷贝，自包含）
    std::function<void(UpgradeStep step, size_t done, size_t total)> process_callback;  // 进度回调（空则忽略）
    std::stop_token stop_token;                                    // 中断令牌（默认空 = 不中断）

    // 时序参数（毫秒）
    int bootMs = 300;   // 进 bootloader 后等待
    int frameMs = 10;   // 帧间延时
    int failMs = 5;     // 读失败重试间隔
    int busyMs = 20;    // BUSY 重试间隔
    int retryN = 20;    // 读重试次数
};

// 传感器语义接口：继承 I2CDevice（获得总线+地址+传输），提供 info/readValue/upgrade。
class I2CSensor : public I2CDevice {
public:
    I2CSensor(int bus, uint8_t addr, uint8_t bootAddr = cfg::kBootloaderAddr);

    SensorInfo info();                                  // 读版本/状态/单位/从机地址
    ForceReading readValue();                           // 读力值

    // 是否已在 bootloader（设备地址 == bootloader 地址）
    bool inBootloader() const { return address() == bootAddr_; }
    // 返回 true = 完整完成（已退出 bootloader）；false = 被 stop_token 中断（设备留在 bootloader）。出错抛异常。
    // 若设备地址 == bootloader 地址，自动跳过标定/进 bootloader，直接烧录。
    bool upgrade(const UpgradeContext& ctx);            // 完整升级：标定→bootloader→烧录→退出

private:
    void enterCalibration();       // 写 0x25 + [0x55,0xAA,0x0D,0x0A]
    void enterBootloader();        // 写 0x60 + [0xC2,0xAA,0x0D,0x0A]
    void validateImage(const FlashImage& img);
    bool burn(const UpgradeContext& ctx);   // 握手→擦→写→校验→退出（走 bootloader 0x64），返回是否被中断

    // 传感器寄存器读（走 addr_）
    int32_t readForce();
    uint8_t readStatus();
    uint8_t readDecimalPoint();
    uint8_t readUnit();
    uint16_t readHwVersion();
    uint16_t readSwVersion();
    uint8_t readSlaveAddress();

    uint8_t bootAddr_;   // bootloader 地址（默认 0x64）
};
