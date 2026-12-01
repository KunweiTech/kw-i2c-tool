#include "kw-i2c-tool/utils_i2c.h"
#include "kw-i2c-tool/i2c_device.h"
#include "kw-i2c-tool/i2c_sensor.h"
#include <stdexcept>
#include <algorithm>

std::vector<std::shared_ptr<I2CDevice>> UtilsI2C::scan(const std::vector<uint8_t>& addrs, uint8_t bootAddr) {
    std::vector<std::shared_ptr<I2CDevice>> devices;

    for (int bus : I2CDevice::listBuses()) {
        // 用一个临时传输探测地址：ACK 即认为该地址有设备
        std::vector<uint8_t> found;
        I2CDevice probe(bus, 0);
        try {
            probe.open();
        } catch (const std::exception&) {
            continue;  // 该总线不可用，跳过
        }

        if (addrs.empty()) {
            // 空则扫全部地址 0x08~0x77
            for (int a = 0x08; a <= 0x77; ++a) {
                try {
                    probe.readAt(static_cast<uint8_t>(a), 1);
                    found.push_back(static_cast<uint8_t>(a));
                } catch (const std::exception&) {
                    // 无设备响应，忽略
                }
            }
        } else {
            for (uint8_t a : addrs) {
                if (std::find(found.begin(), found.end(), a) != found.end()) continue;  // 去重
                try {
                    probe.readAt(a, 1);
                    found.push_back(a);
                } catch (const std::exception&) {
                    // 无设备响应，忽略
                }
            }
        }
        probe.close();

        for (uint8_t addr : found)
            devices.push_back(std::make_shared<I2CSensor>(bus, addr, bootAddr));
    }
    return devices;
}
