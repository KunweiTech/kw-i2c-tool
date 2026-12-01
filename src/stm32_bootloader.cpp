#include "kw-i2c-tool/stm32_bootloader.h"
#include "kw-i2c-tool/config.h"
#include <stdexcept>
#include <string>
#include <cstdio>
#include <chrono>
#include <thread>

namespace {
constexpr uint8_t kAck  = 0x79;
constexpr uint8_t kNack = 0x1F;
constexpr uint8_t kBusy = 0x76;

std::string hex8(uint8_t b) {
    char buf[4];
    std::snprintf(buf, sizeof buf, "%02X", b);
    return buf;
}
} // namespace

Stm32Bootloader::Stm32Bootloader(I2CDevice& bus, uint8_t bootAddr, int frameMs, int failMs, int busyMs, int retryN)
    : bus_(bus), bootAddr_(bootAddr), frameMs_(frameMs), failMs_(failMs), busyMs_(busyMs), retryN_(retryN) {}

void Stm32Bootloader::expectAck() {
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));  // 等 bootloader 处理完命令再读 ACK
    for (int i = 0; i < retryN_; ++i) {
        std::vector<uint8_t> r;
        try {
            r = bus_.readAt(bootAddr_, 1);
        } catch (const std::exception&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(failMs_));  // 读失败(EIO)，5ms 后重试
            continue;
        }
        uint8_t b = r[0];
        if (b == kAck)  return;
        if (b == kNack) throw std::runtime_error("bootloader 返回 NACK");
        if (b == kBusy) { std::this_thread::sleep_for(std::chrono::milliseconds(busyMs_)); continue; }
        throw std::runtime_error("bootloader 返回未知字节 0x" + hex8(b));
    }
    throw std::runtime_error("bootloader 长时间无响应");
}

void Stm32Bootloader::sendCommand(uint8_t cmd) {
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));  // 命令间隔：等 bootloader 回到空闲接收状态
    bus_.writeAt(bootAddr_,{cmd, static_cast<uint8_t>(~cmd)});
    expectAck();
}

void Stm32Bootloader::sendAddress(uint32_t addr) {
    std::vector<uint8_t> a = {
        static_cast<uint8_t>(addr >> 24),
        static_cast<uint8_t>(addr >> 16),
        static_cast<uint8_t>(addr >> 8),
        static_cast<uint8_t>(addr)
    };
    uint8_t cks = 0;
    for (auto b : a) cks ^= b;
    a.push_back(cks);
    bus_.writeAt(bootAddr_,a);
    expectAck();
}

uint16_t Stm32Bootloader::getPid() {
    sendCommand(0x02);
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));
    // N(=1) + PID(2字节)
    auto resp = readResponse(3);
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));
    readTrailingAck();  // 末尾 ACK 单独读掉，bootloader 才回空闲
    return static_cast<uint16_t>((resp[1] << 8) | resp[2]);
}

uint8_t Stm32Bootloader::getVersion() {
    sendCommand(0x01);
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));
    auto resp = readResponse(1);  // 版本(1字节)
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));
    readTrailingAck();
    return resp[0];
}

std::vector<uint8_t> Stm32Bootloader::get() {
    sendCommand(0x00);
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));
    // N(=11) + 12字节数据 = 13 字节
    auto resp = readResponse(13);
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));
    readTrailingAck();
    return std::vector<uint8_t>(resp.begin() + 1, resp.end());
}

// 读掉响应末尾的 ACK 字节（若存在）。bootloader 发送完数据后会再发一个 ACK，
// 若不读掉它会一直拉低 SCL 等我们读，导致下一个命令写超时。
void Stm32Bootloader::readTrailingAck() {
    try {
        readResponse(1);
    } catch (const std::exception&) {
        // 无末尾 ACK 时忽略
    }
}

std::vector<uint8_t> Stm32Bootloader::readResponse(size_t n) {
    for (int i = 0; i < retryN_; ++i) {
        try {
            return bus_.readAt(bootAddr_, n);
        } catch (const std::exception&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(failMs_));  // 读失败，5ms 后重试
        }
    }
    throw std::runtime_error("读取响应多次失败");
}

std::vector<uint8_t> Stm32Bootloader::readMemory(uint32_t addr, size_t n) {
    if (n == 0 || n > 256)
        throw std::runtime_error("读长度必须在 1..256 之间");
    sendCommand(0x11);
    sendAddress(addr);
    uint8_t nn = static_cast<uint8_t>(n - 1);
    bus_.writeAt(bootAddr_,{nn, static_cast<uint8_t>(~nn)});  // N + 补码校验
    expectAck();                                   // 读 ACK
    std::this_thread::sleep_for(std::chrono::milliseconds(frameMs_));
    return readResponse(n);                        // 读 N+1 数据字节
}

void Stm32Bootloader::writeMemory(uint32_t addr, const std::vector<uint8_t>& data, bool awaitAck) {
    if (data.empty() || data.size() > 256)
        throw std::runtime_error("写长度必须在 1..256 之间");
    sendCommand(0x31);
    sendAddress(addr);

    uint8_t n = static_cast<uint8_t>(data.size() - 1);
    std::vector<uint8_t> buf;
    buf.reserve(data.size() + 2);
    buf.push_back(n);
    uint8_t cks = n;
    for (auto b : data) { buf.push_back(b); cks ^= b; }
    buf.push_back(cks);
    bus_.writeAt(bootAddr_,buf);
    if (awaitAck) expectAck();
}

void Stm32Bootloader::eraseGlobal() {
    sendCommand(0x44);
    bus_.writeAt(bootAddr_,{0xFF, 0xFF, 0x00});  // 特殊代码 0xFFFF = 全局擦除，校验 0x00
    expectAck();
}

// AN4221 I2C 扩展擦除：命令 → 页数-1(2字节MSB+校验) → 页号列表(每页2字节MSB+校验)
void Stm32Bootloader::erasePages(uint8_t numPages) {
    if (numPages == 0 || numPages > 255)
        throw std::runtime_error("页数必须在 1..255 之间");
    sendCommand(0x44);

    // 数据帧1：页数-1（2 字节 MSB 在前）+ 校验
    uint16_t n = static_cast<uint16_t>(numPages - 1);
    uint8_t hi = static_cast<uint8_t>((n >> 8) & 0xFF);
    uint8_t lo = static_cast<uint8_t>(n & 0xFF);
    bus_.writeAt(bootAddr_,{hi, lo, static_cast<uint8_t>(hi ^ lo)});
    expectAck();

    // 数据帧2：页号列表（每页 2 字节 MSB 在前）+ 校验
    std::vector<uint8_t> f2;
    uint8_t cks = 0;
    for (uint16_t p = 0; p < numPages; ++p) {
        uint8_t phi = static_cast<uint8_t>((p >> 8) & 0xFF);
        uint8_t plo = static_cast<uint8_t>(p & 0xFF);
        f2.push_back(phi);
        f2.push_back(plo);
        cks ^= phi;
        cks ^= plo;
    }
    f2.push_back(cks);
    bus_.writeAt(bootAddr_,f2);
    expectAck();
}

void Stm32Bootloader::go(uint32_t addr) {
    sendCommand(0x21);
    sendAddress(addr);
}

void Stm32Bootloader::exitBootloader() {
    // 读当前 FLASH_OPTR 低 32 位，只清 nBOOT0，保留 RDP/BOR/nBOOT_SEL 等其它位
    auto opt = readMemory(cfg::kOptrAddr, 4);
    uint32_t val = static_cast<uint32_t>(opt[0]) |
                   (static_cast<uint32_t>(opt[1]) << 8) |
                   (static_cast<uint32_t>(opt[2]) << 16) |
                   (static_cast<uint32_t>(opt[3]) << 24);
    val |= (1u << cfg::kNBoot0Bit);  // nBOOT0 = 1 -> 下次上电从主 flash 启动（反逻辑：0=bootloader）

    // 写 8 字节：低 32 位 = value，高 32 位 = ~value（补码）
    std::vector<uint8_t> data = {
        static_cast<uint8_t>(val & 0xFF),
        static_cast<uint8_t>((val >> 8) & 0xFF),
        static_cast<uint8_t>((val >> 16) & 0xFF),
        static_cast<uint8_t>((val >> 24) & 0xFF),
        static_cast<uint8_t>(~val & 0xFF),
        static_cast<uint8_t>((~val >> 8) & 0xFF),
        static_cast<uint8_t>((~val >> 16) & 0xFF),
        static_cast<uint8_t>((~val >> 24) & 0xFF),
    };
    // 写 OPTR 会触发芯片复位/重新加载选项字节，bootloader 不再返回 ACK，所以不等待。
    writeMemory(cfg::kOptrAddr, data, /*awaitAck=*/false);
}
