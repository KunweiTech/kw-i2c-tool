// Linux 实现（/dev/i2c-N + I2C_RDWR）。
// 整个文件用 #ifndef _WIN32 守卫：CMake 用 file(GLOB) 收集所有 *.cpp 时，
// Windows 平台编译本文件为空，不会把 linux/i2c 头文件混进来。
#ifndef _WIN32

#include "kw-i2c-tool/i2c_device.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <cerrno>
#include <cstring>
#include <string>
#include <iostream>
#include <stdexcept>

void I2CDevice::open() {
    std::string path = "/dev/i2c-" + std::to_string(bus_);
    fd_ = ::open(path.c_str(), O_RDWR);
    if (fd_ < 0)
        throw std::runtime_error("无法打开 " + path + ": " + std::strerror(errno));
}

void I2CDevice::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool I2CDevice::isOpen() const { return fd_ >= 0; }

std::vector<int> I2CDevice::listBuses() {
    // 简单枚举 /dev/i2c-0 .. /dev/i2c-31（存在即认为该总线可用）
    std::vector<int> buses;
    for (int i = 0; i < 32; ++i) {
        if (::access(("/dev/i2c-" + std::to_string(i)).c_str(), F_OK) == 0)
            buses.push_back(i);
    }
    return buses;
}

void I2CDevice::writeRaw(uint8_t addr, const std::vector<uint8_t>& data) {
    if (data.empty()) return;
    struct i2c_msg msg;
    msg.addr  = addr;
    msg.flags = 0;
    msg.len   = static_cast<__u16>(data.size());
    msg.buf   = const_cast<uint8_t*>(data.data());

    struct i2c_rdwr_ioctl_data rdwr;
    rdwr.msgs  = &msg;
    rdwr.nmsgs = 1;
    if (ioctl(fd_, I2C_RDWR, &rdwr) < 0) {
        if (g_i2cVerbose)
            std::cerr << "[i2c] WRITE addr=0x" << std::hex << (int)addr << " len=" << data.size()
                      << " FAILED errno=" << errno << " (" << std::strerror(errno) << ")\n" << std::dec;
        throw std::runtime_error("I2C 写失败: " + std::string(std::strerror(errno)));
    }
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

    struct i2c_msg msg;
    msg.addr  = addr;
    msg.flags = I2C_M_RD;
    msg.len   = static_cast<__u16>(n);
    msg.buf   = buf.data();

    struct i2c_rdwr_ioctl_data rdwr;
    rdwr.msgs  = &msg;
    rdwr.nmsgs = 1;
    if (ioctl(fd_, I2C_RDWR, &rdwr) < 0) {
        if (g_i2cVerbose)
            std::cerr << "[i2c] READ addr=0x" << std::hex << (int)addr << " len=" << n
                      << " FAILED errno=" << errno << " (" << std::strerror(errno) << ")\n" << std::dec;
        throw std::runtime_error("I2C 读失败: " + std::string(std::strerror(errno)));
    }
    if (g_i2cVerbose) {
        std::cerr << "[i2c] READ addr=0x" << std::hex << (int)addr << " [";
        for (size_t i = 0; i < buf.size(); ++i)
            std::cerr << (i ? " " : "") << (int)buf[i];
        std::cerr << "] OK\n" << std::dec;
    }
    return buf;
}

std::vector<uint8_t> I2CDevice::readRegisterRaw(uint8_t addr, uint8_t reg, size_t n) {
    // 标准 I2C 寄存器读：写寄存器地址 + 重复起始 + 读，用一次 I2C_RDWR 完成
    std::vector<uint8_t> buf(n);
    if (n == 0) return buf;

    uint8_t reg_byte = reg;
    struct i2c_msg msgs[2];
    msgs[0].addr  = addr;
    msgs[0].flags = 0;
    msgs[0].len   = 1;
    msgs[0].buf   = &reg_byte;
    msgs[1].addr  = addr;
    msgs[1].flags = I2C_M_RD;
    msgs[1].len   = static_cast<__u16>(n);
    msgs[1].buf   = buf.data();

    struct i2c_rdwr_ioctl_data rdwr;
    rdwr.msgs  = msgs;
    rdwr.nmsgs = 2;
    if (ioctl(fd_, I2C_RDWR, &rdwr) < 0)
        throw std::runtime_error("I2C 读失败: " + std::string(std::strerror(errno)));
    return buf;
}

void I2CDevice::writeRegisterRaw(uint8_t addr, uint8_t reg, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> buf;
    buf.reserve(1 + data.size());
    buf.push_back(reg);
    buf.insert(buf.end(), data.begin(), data.end());
    writeRaw(addr, buf);
}

#endif  // !_WIN32
