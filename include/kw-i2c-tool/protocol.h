#pragma once
#include <cstdint>
#include <string>

// 传感器通信协议（TS-I2C-400K-CRC-BD）特有的数据解释与格式化。
// 纯逻辑、无状态，GUI / CLI / 库内部共用，避免各写一套。
class I2CSensorProtocol {
public:
    // 硬件版本：0x4101 -> "A01"（高字节为字母 A-Z，低字节为两位数字）
    static std::string formatHwVersion(uint16_t hw);

    // 软件版本：raw=1001 -> "1.0.0.1"
    static std::string formatSwVersion(uint16_t sw);

    // 单位名：0=kg, 1=g, 2=N，其它返回 "?"
    static const char* unitName(uint8_t unit);

    // 力值（不含单位）：raw=1000, dp=2 -> "10.00"
    static std::string formatForceValue(int32_t raw, uint8_t dp);

    // 力值（含单位）：raw=1000, dp=2, unit=2 -> "10.00N"
    static std::string formatForce(int32_t raw, uint8_t dp, uint8_t unit);
};
