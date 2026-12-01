#pragma once
#include <cstdint>
#include <vector>
#include <memory>

class I2CDevice;

// I2C 工具函数（全 static）。
class UtilsI2C {
public:
    // 只扫描指定地址（addrs），返回匹配的 I2CSensor 对象（用 bootAddr 构造）。
    // 实际类型为 I2CSensor，调用方用 std::static_pointer_cast<I2CSensor> 获取语义接口。
    static std::vector<std::shared_ptr<I2CDevice>> scan(const std::vector<uint8_t>& addrs, uint8_t bootAddr);
};
