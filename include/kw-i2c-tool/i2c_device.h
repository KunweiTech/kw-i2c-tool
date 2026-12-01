#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

// 全局 I2C 调试开关（-v / --verbose）
extern bool g_i2cVerbose;

// I2C 设备基类：持有「总线 + 设备地址 + 传输句柄」，封装底层 I2C 传输。
// 平台差异在 .cpp 里用 #ifdef 区分，本接口保持一致。
//
// bus 语义（跨平台统一为 int「总线号」，但稳定性不同）：
//   - Linux：/dev/i2c-N 的总线号，由内核/设备树决定，插拔通常稳定。
//   - Windows：DevicesScan 枚举的下标（0..N-1），受 USB 枚举顺序影响，仅会话内有效，
//     跨会话（换 USB 口 / 重启）可能变化。若需跨会话稳定指向某台适配器，须在更高层按 SN 命名。
//
// 设计约定：每个实例各自 open 总线（同总线多设备 = 多个独立句柄），
// 因此「一条总线一个线程」由调用方保证（同总线设备不要跨线程同时操作）。
class I2CDevice {
public:
    // bus 语义见类注释（Linux=/dev/i2c-N 稳定；Windows=枚举下标，会话内有效）
    I2CDevice(int bus, uint8_t addr);
    virtual ~I2CDevice();
    I2CDevice(const I2CDevice&) = delete;
    I2CDevice& operator=(const I2CDevice&) = delete;

    int bus() const { return bus_; }
    uint8_t address() const { return addr_; }

    void open();
    void close();
    bool isOpen() const;

    // 以 addr_ 收发
    void write(const std::vector<uint8_t>& data);
    std::vector<uint8_t> read(size_t n);
    std::vector<uint8_t> readRegister(uint8_t reg, size_t n);
    void writeRegister(uint8_t reg, const std::vector<uint8_t>& data);

    // 以显式地址收发（bootloader 0x64 等，不改动设备身份 addr_）
    void writeAt(uint8_t addr, const std::vector<uint8_t>& data);
    std::vector<uint8_t> readAt(uint8_t addr, size_t n);

    // 枚举可用总线号（Windows：JooIee 设备序号 0..N-1，会话内有效；Linux：/dev/i2c-N 的总线号，稳定）
    static std::vector<int> listBuses();

private:
    // 平台相关底层实现（addr 均为 7-bit 地址）
    void writeRaw(uint8_t addr, const std::vector<uint8_t>& data);
    std::vector<uint8_t> readRaw(uint8_t addr, size_t n);
    std::vector<uint8_t> readRegisterRaw(uint8_t addr, uint8_t reg, size_t n);
    void writeRegisterRaw(uint8_t addr, uint8_t reg, const std::vector<uint8_t>& data);

    int bus_;
    uint8_t addr_;
#ifdef _WIN32
    void* hdev_ = nullptr;   // JooIee 设备句柄（DevOpen 返回）
#else
    int fd_ = -1;            // /dev/i2c-N 文件描述符
#endif
};
