#include "kw-i2c-tool/i2c_sensor.h"
#include "kw-i2c-tool/protocol.h"
#include "kw-i2c-tool/stm32_bootloader.h"
#include <stdexcept>
#include <algorithm>
#include <sstream>
#include <chrono>
#include <thread>

const char* upgradeStepName(UpgradeStep step) {
    switch (step) {
    case UpgradeStep::EnterCalibration: return "进入标定";
    case UpgradeStep::EnterBootloader:  return "进入 bootloader";
    case UpgradeStep::Handshake:        return "握手";
    case UpgradeStep::Erase:            return "擦除";
    case UpgradeStep::Write:            return "写入";
    case UpgradeStep::Verify:           return "检查中";
    case UpgradeStep::Exit:             return "退出 bootloader";
    }
    return "";
}

I2CSensor::I2CSensor(int bus, uint8_t addr, uint8_t bootAddr)
    : I2CDevice(bus, addr), bootAddr_(bootAddr) {}

// ---- 传感器寄存器读（走 addr_）----

int32_t I2CSensor::readForce() {
    auto b = readRegister(0x00, 4);
    uint32_t u = (static_cast<uint32_t>(b[0]) << 24) |
                 (static_cast<uint32_t>(b[1]) << 16) |
                 (static_cast<uint32_t>(b[2]) << 8) |
                 static_cast<uint32_t>(b[3]);
    return static_cast<int32_t>(u);
}

uint8_t I2CSensor::readStatus()       { return readRegister(0x04, 1)[0]; }
uint8_t I2CSensor::readDecimalPoint() { return readRegister(0x06, 1)[0]; }
uint8_t I2CSensor::readUnit()         { return readRegister(0x07, 1)[0]; }

uint16_t I2CSensor::readHwVersion() {
    auto b = readRegister(0x0C, 2);
    return static_cast<uint16_t>(b[0] | (b[1] << 8));  // 小端
}

uint16_t I2CSensor::readSwVersion() {
    auto b = readRegister(0x0E, 2);
    return static_cast<uint16_t>(b[0] | (b[1] << 8));  // 小端
}

uint8_t I2CSensor::readSlaveAddress() { return readRegister(0x21, 1)[0]; }

void I2CSensor::enterCalibration() {
    std::vector<uint8_t> magic(cfg::kCalibrationMagic.begin(), cfg::kCalibrationMagic.end());
    writeRegister(cfg::kCalibrationReg, magic);
}

void I2CSensor::enterBootloader() {
    std::vector<uint8_t> magic(cfg::kBootloaderMagic.begin(), cfg::kBootloaderMagic.end());
    writeRegister(cfg::kBootloaderReg, magic);
}

// ---- 语义接口 ----

SensorInfo I2CSensor::info() {
    SensorInfo s;
    s.hwVersion = readHwVersion();
    s.swVersion = readSwVersion();
    s.status = readStatus();
    s.decimalPoint = readDecimalPoint();
    s.unit = readUnit();
    s.slaveAddress = readSlaveAddress();
    return s;
}

ForceReading I2CSensor::readValue() {
    ForceReading r;
    r.raw = readForce();
    r.decimalPoint = readDecimalPoint();
    r.unit = readUnit();
    r.formatted = I2CSensorProtocol::formatForce(r.raw, r.decimalPoint, r.unit);
    return r;
}

void I2CSensor::validateImage(const FlashImage& img) {
    uint32_t maxEnd = cfg::kFlashBase + cfg::kFirmwarePages * cfg::kFlashPageSize;
    if (img.start < cfg::kFlashBase || img.end() > maxEnd) {
        std::ostringstream oss;
        oss << "固件地址范围 0x" << std::hex << img.start << "-0x" << img.end()
            << " 超出可擦除范围 0x" << cfg::kFlashBase << "-0x" << maxEnd
            << " (前 " << std::dec << cfg::kFirmwarePages << " 页)";
        throw std::runtime_error(oss.str());
    }
}

bool I2CSensor::burn(const UpgradeContext& ctx) {
    const FlashImage& img = ctx.image;
    // 握手 + 烧录（bootloader 固定地址 0x64，Stm32Bootloader 内部用 readAt/writeAt 显式寻址）
    Stm32Bootloader bl(*this, bootAddr_, ctx.frameMs, ctx.failMs, ctx.busyMs, ctx.retryN);
    if (ctx.stop_token.stop_requested()) return false;

    if (ctx.process_callback) ctx.process_callback(UpgradeStep::Handshake, 0, 0);
    bl.getPid();                         // 握手

    if (ctx.process_callback) ctx.process_callback(UpgradeStep::Erase, 0, 0);
    bl.erasePages(cfg::kFirmwarePages);  // 擦前 12 页
    if (ctx.stop_token.stop_requested()) return false;

    const size_t kChunk = 256;
    if (ctx.process_callback) ctx.process_callback(UpgradeStep::Write, 0, img.data.size());
    for (size_t off = 0; off < img.data.size(); off += kChunk) {
        if (ctx.stop_token.stop_requested()) return false;
        size_t n = std::min(kChunk, img.data.size() - off);
        std::vector<uint8_t> block(img.data.begin() + off, img.data.begin() + off + n);
        while (block.size() % 4 != 0) block.push_back(0xFF);  // 4 字节对齐
        bl.writeMemory(static_cast<uint32_t>(img.start + off), block);
        if (ctx.process_callback) ctx.process_callback(UpgradeStep::Write, off + n, img.data.size());
    }

    if (ctx.process_callback) ctx.process_callback(UpgradeStep::Verify, 0, img.data.size());
    for (size_t off = 0; off < img.data.size(); off += kChunk) {
        if (ctx.stop_token.stop_requested()) return false;
        size_t n = std::min(kChunk, img.data.size() - off);
        auto rb = bl.readMemory(static_cast<uint32_t>(img.start + off), n);
        if (!std::equal(rb.begin(), rb.end(), img.data.begin() + off)) {
            std::ostringstream oss;
            oss << "校验失败 @ 0x" << std::hex << (img.start + off);
            throw std::runtime_error(oss.str());
        }
        if (ctx.process_callback) ctx.process_callback(UpgradeStep::Verify, off + n, img.data.size());
    }

    // 校验通过后才退出 bootloader（被中断时已 return，设备留在 bootloader）
    if (ctx.process_callback) ctx.process_callback(UpgradeStep::Exit, 0, 0);
    bl.exitBootloader();
    return true;
}

bool I2CSensor::upgrade(const UpgradeContext& ctx) {
    validateImage(ctx.image);
    if (inBootloader())
        return burn(ctx);   // 已在 bootloader（0x64），跳过标定/进 bootloader

    if (ctx.process_callback) ctx.process_callback(UpgradeStep::EnterCalibration, 0, 0);
    enterCalibration();
    if (ctx.process_callback) ctx.process_callback(UpgradeStep::EnterBootloader, 0, 0);
    enterBootloader();
    std::this_thread::sleep_for(std::chrono::milliseconds(ctx.bootMs));  // 等 bootloader 启动
    return burn(ctx);
}
