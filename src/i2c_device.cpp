#include "kw-i2c-tool/i2c_device.h"

// 全局 I2C 调试开关定义（声明见 i2c_device.h）
bool g_i2cVerbose = false;

I2CDevice::I2CDevice(int bus, uint8_t addr) : bus_(bus), addr_(addr) {}

// 析构时释放传输句柄（否则句柄泄漏，影响后续重新扫描/打开）
I2CDevice::~I2CDevice() {
    close();
}

// 公共 API：转发到 addr_ / 显式地址。底层平台实现在 i2c_device_win.cpp / i2c_device_linux.cpp。
void I2CDevice::write(const std::vector<uint8_t>& data) {
    writeRaw(addr_, data);
}

std::vector<uint8_t> I2CDevice::read(size_t n) {
    return readRaw(addr_, n);
}

std::vector<uint8_t> I2CDevice::readRegister(uint8_t reg, size_t n) {
    return readRegisterRaw(addr_, reg, n);
}

void I2CDevice::writeRegister(uint8_t reg, const std::vector<uint8_t>& data) {
    writeRegisterRaw(addr_, reg, data);
}

void I2CDevice::writeAt(uint8_t addr, const std::vector<uint8_t>& data) {
    writeRaw(addr, data);
}

std::vector<uint8_t> I2CDevice::readAt(uint8_t addr, size_t n) {
    return readRaw(addr, n);
}
