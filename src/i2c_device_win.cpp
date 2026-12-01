// Windows 实现（JooIee JI2C USB 适配器 jtool.dll）。
// 整个文件用 #ifdef _WIN32 守卫：CMake 用 file(GLOB) 收集所有 *.cpp 时，
// 非 Windows 平台编译本文件为空，不会把 jtool 头文件混进来。
#ifdef _WIN32

#include "kw-i2c-tool/i2c_device.h"
#include <string>
#include <iostream>
#include <stdexcept>

// jtool.h 是 C ABI，头文件里没有 extern "C" 保护，必须手动包住，
// 否则 C++ 名字修饰会导致链接时报“无法解析的外部符号”。
extern "C" {
#include "jtool.h"
}

namespace {
void checkErr(ErrorType e, const char* what) {
    if (e != ErrNone)
        throw std::runtime_error(std::string(what) + ": error=" +
                                 std::to_string(static_cast<int>(e)));
}

// jtool 的 slave_addr 是 8bit 写地址（7bit 地址左移 1 位，读写位由 SDK 内部处理）。
// 项目内部统一用 7bit 地址（与传感器 PDF 一致），传给 jtool 前左移。
inline uint8_t jtoolAddr(uint8_t addr7bit) {
    return static_cast<uint8_t>(addr7bit << 1);
}

// 从 DevicesScan 返回的列表里解析第 index 个设备的 SN。
// 列表格式：每行 "JTool-I2C (SN:xxxxxxxxxxxx) (ID:0)"，行之间 \r\n 分隔。
std::string parseSn(const char* list, int index) {
    if (!list) return {};
    std::string s(list);
    size_t pos = 0;
    int i = 0;
    while (pos < s.size()) {
        size_t eol = s.find('\n', pos);
        std::string line = s.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (i == index) {
            const char* kSn = "SN:";
            size_t p = line.find(kSn);
            if (p != std::string::npos) {
                p += 3;  // 跳过 "SN:"
                size_t e = line.find(')', p);
                if (e != std::string::npos)
                    return line.substr(p, e - p);
            }
            return {};
        }
        if (eol == std::string::npos) break;
        pos = eol + 1;
        ++i;
    }
    return {};
}
} // namespace

void I2CDevice::open() {
    // bus_ = 设备序号（DevicesScan 列表下标，0 起）
    int cnt = 0;
    char* list = DevicesScan(dev_i2c, &cnt);
    if (g_i2cVerbose) {
        std::cerr << "[i2c] DevicesScan: cnt=" << cnt;
        if (list) std::cerr << " list=\"" << list << "\"";
        std::cerr << "\n";
    }
    if (cnt <= 0)
        throw std::runtime_error("未找到 JooIee I2C 设备");
    if (bus_ < 0 || bus_ >= cnt)
        throw std::runtime_error("设备序号 " + std::to_string(bus_) +
                                 " 超出范围(共 " + std::to_string(cnt) + " 个)");

    // 多设备时各设备 ID 可能都为 0（默认），SN 才是唯一标识，优先按 SN 打开。
    // 实测 SDK 对首个设备的 SN 匹配偶发失效（疑似 bug），失败时回退按 Id 打开（首台 Id=0 可命中）。
    std::string sn = parseSn(list, bus_);
    if (g_i2cVerbose)
        std::cerr << "[i2c] bus=" << bus_ << " SN=\"" << sn << "\"\n";

    hdev_ = nullptr;
    if (!sn.empty())
        hdev_ = DevOpen(dev_i2c, sn.data(), 0);
    if (!hdev_)
        hdev_ = DevOpen(dev_i2c, nullptr, bus_);
    if (!hdev_)
        throw std::runtime_error("打开 JooIee I2C 设备失败 (bus=" + std::to_string(bus_) + ")");
}

void I2CDevice::close() {
    if (hdev_) { DevClose(hdev_); hdev_ = nullptr; }
}

bool I2CDevice::isOpen() const { return hdev_ != nullptr; }

std::vector<int> I2CDevice::listBuses() {
    int cnt = 0;
    char* list = DevicesScan(dev_i2c, &cnt);
    (void)list;
    std::vector<int> buses;
    buses.reserve(cnt > 0 ? static_cast<size_t>(cnt) : 0);
    for (int i = 0; i < cnt; ++i) buses.push_back(i);
    return buses;
}

void I2CDevice::writeRaw(uint8_t addr, const std::vector<uint8_t>& data) {
    if (data.empty()) return;
    checkErr(I2CWrite(hdev_, jtoolAddr(addr), REGADDR_NONE, 0,
                      static_cast<uint16_t>(data.size()),
                      const_cast<uint8_t*>(data.data())), "I2C 写失败");
    if (g_i2cVerbose) {
        std::cerr << "[i2c] WRITE addr=0x" << std::hex << (int)addr << " [";
        for (size_t i = 0; i < data.size(); ++i)
            std::cerr << (i ? " " : "") << (int)data[i];
        std::cerr << "] OK\n" << std::dec;
    }
}

std::vector<uint8_t> I2CDevice::readRaw(uint8_t addr, size_t n) {
    std::vector<uint8_t> buf(n);
    if (n == 0) return buf;
    checkErr(I2CRead(hdev_, jtoolAddr(addr), REGADDR_NONE, 0,
                     static_cast<uint16_t>(n), buf.data()), "I2C 读失败");
    if (g_i2cVerbose) {
        std::cerr << "[i2c] READ addr=0x" << std::hex << (int)addr << " [";
        for (size_t i = 0; i < buf.size(); ++i)
            std::cerr << (i ? " " : "") << (int)buf[i];
        std::cerr << "] OK\n" << std::dec;
    }
    return buf;
}

std::vector<uint8_t> I2CDevice::readRegisterRaw(uint8_t addr, uint8_t reg, size_t n) {
    // REGADDR_8Bit：SDK 内部完成「写寄存器地址 + 重复起始 + 读」的组合事务
    std::vector<uint8_t> buf(n);
    if (n == 0) return buf;
    checkErr(I2CRead(hdev_, jtoolAddr(addr), REGADDR_8Bit, reg,
                     static_cast<uint16_t>(n), buf.data()), "I2C 读寄存器失败");
    return buf;
}

void I2CDevice::writeRegisterRaw(uint8_t addr, uint8_t reg, const std::vector<uint8_t>& data) {
    checkErr(I2CWrite(hdev_, jtoolAddr(addr), REGADDR_8Bit, reg,
                      static_cast<uint16_t>(data.size()),
                      const_cast<uint8_t*>(data.data())), "I2C 写寄存器失败");
    if (g_i2cVerbose) {
        std::cerr << "[i2c] WRITEREG addr=0x" << std::hex << (int)addr
                  << " reg=0x" << (int)reg << " [";
        for (size_t i = 0; i < data.size(); ++i)
            std::cerr << (i ? " " : "") << (int)data[i];
        std::cerr << "] OK\n" << std::dec;
    }
}

#endif  // _WIN32
