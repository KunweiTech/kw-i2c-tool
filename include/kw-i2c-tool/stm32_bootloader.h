#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include "kw-i2c-tool/i2c_device.h"

// AN4221 (STM32 I2C bootloader) 客户端。
// 命令帧：操作码 + 按位取反；ACK=0x79, NACK=0x1F, BUSY=0x76。
// 内存类命令（Read/Write/Go）在命令字后跟 4 字节地址(MSB 在前) + XOR 校验。
class Stm32Bootloader {
public:
    explicit Stm32Bootloader(I2CDevice& bus, uint8_t bootAddr, int frameMs, int failMs, int busyMs, int retryN);

    uint16_t getPid();                                   // 0x02 芯片 PID
    uint8_t getVersion();                                // 0x01
    std::vector<uint8_t> get();                          // 0x00 协议版本 + 支持命令

    std::vector<uint8_t> readMemory(uint32_t addr, size_t n);         // 0x11，n ∈ [1,256]
    void writeMemory(uint32_t addr, const std::vector<uint8_t>& data, bool awaitAck = true); // 0x31，≤256 字节；写 OPTR 后芯片复位无 ACK，传 false
    void eraseGlobal();                                  // 0x44 + 0xFF 0x00 全局擦除
    void erasePages(uint8_t numPages);                   // 0x44 擦除前 numPages 页
    void go(uint32_t addr);                              // 0x21 跳转
    void exitBootloader();                               // 写 nBOOT0=0（下次上电回正常模式）

private:
    void sendCommand(uint8_t cmd);
    void sendAddress(uint32_t addr);
    void expectAck();
    std::vector<uint8_t> readResponse(size_t n);
    void readTrailingAck();

    I2CDevice& bus_;
    uint8_t bootAddr_;
    int frameMs_;
    int failMs_;
    int busyMs_;
    int retryN_;
};
