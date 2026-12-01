#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <memory>
#include <cstdlib>
#include "console.h"

#include "kw-i2c-tool/config.h"
#include "kw-i2c-tool/crc8.h"
#include "kw-i2c-tool/intel_hex.h"
#include "kw-i2c-tool/i2c_sensor.h"
#include "kw-i2c-tool/protocol.h"
#include "kw-i2c-tool/utils_i2c.h"

using namespace std;

static constexpr char VERSION_NUMBER[] = "1.0.0";

// ---- 命令行常量 ----
// 命令
static constexpr const char* kCmdUpgrade   = "upgrade";
static constexpr const char* kCmdInfo      = "info";
static constexpr const char* kCmdReadForce = "read-force";
static constexpr const char* kCmdScan      = "scan";
static constexpr const char* kCmdSelfTest  = "self-test";
static constexpr const char* kCmdHelp      = "help";

// 选项（时序：延迟用 delay、间隔用 interval、数量用 count）
static constexpr const char* kOptBus            = "--bus";
static constexpr const char* kOptBusShort       = "-b";
static constexpr const char* kOptAddr           = "--addr";
static constexpr const char* kOptBootAddr       = "--boot-addr";
static constexpr const char* kOptFrameDelayMs   = "--frame-delay-ms";
static constexpr const char* kOptBootDelayMs    = "--boot-delay-ms";
static constexpr const char* kOptFailIntervalMs = "--fail-interval-ms";
static constexpr const char* kOptBusyIntervalMs = "--busy-interval-ms";
static constexpr const char* kOptRetryCount     = "--retry-count";
static constexpr const char* kOptVerbose        = "-v";
static constexpr const char* kOptVerboseLong    = "--verbose";
static constexpr const char* kOptHelpShort      = "-h";
static constexpr const char* kOptHelpLong       = "--help";

static void printUsage() {
    const int kOptCol = 24;   // 选项列宽
    const int kCmdCol = 24;   // 命令列宽

    cout <<
        "kw-i2c-tool v-" << VERSION_NUMBER << " 传感器 I2C 固件升级工具\n\n"
        "用法: kw-i2c-tool [" << kOptBus << " <n>] <命令> [参数]\n\n"
        "全局选项:\n"
        "  " << left << setw(kOptCol) << (string(kOptBus) + " <n>, " + kOptBusShort + " <n>") << "指定 I2C 总线号(默认 " << cfg::kI2cBus << ")\n"
        "  " << left << setw(kOptCol) << (string(kOptAddr) + " <hex>") << "传感器地址(默认 0x20)\n"
        "  " << left << setw(kOptCol) << (string(kOptBootAddr) + " <hex>") << "bootloader 地址(默认 0x64；显式设定则 " << kCmdUpgrade << " 直接烧录)\n"
        "  " << left << setw(kOptCol) << (string(kOptFrameDelayMs) + " <ms>") << "帧间延时(默认 10ms)\n"
        "  " << left << setw(kOptCol) << (string(kOptBootDelayMs) + " <ms>") << "进 bootloader 后等待(默认 300ms)\n"
        "  " << left << setw(kOptCol) << (string(kOptFailIntervalMs) + " <ms>") << "读失败重试间隔(默认 5ms)\n"
        "  " << left << setw(kOptCol) << (string(kOptBusyIntervalMs) + " <ms>") << "BUSY 重试间隔(默认 20ms)\n"
        "  " << left << setw(kOptCol) << (string(kOptRetryCount) + " <n>") << "读重试次数(默认 20)\n"
        "  " << left << setw(kOptCol) << (string(kOptVerbose) + ", " + kOptVerboseLong) << "打印 I2C 收发细节(调试用)\n\n"
        "命令:\n"
        "  " << left << setw(kCmdCol) << (string(kCmdUpgrade) + " <file.hex>") << "固件升级(标定→bootloader→烧录→退出；" << kOptBootAddr << " 设定时直接烧录)\n"
        "  " << left << setw(kCmdCol) << kCmdInfo << "读取传感器信息(版本/状态/从机地址)\n"
        "  " << left << setw(kCmdCol) << kCmdReadForce << "读取当前力值\n"
        "  " << left << setw(kCmdCol) << kCmdScan << "扫描指定地址(传感器/bootloader)\n"
        "  " << left << setw(kCmdCol) << kCmdSelfTest << "CRC-8 自测\n"
        "  " << left << setw(kCmdCol) << kCmdHelp << "显示本帮助\n\n"
        "示例:\n"
        "  kw-i2c-tool " << kCmdUpgrade << " K0HB231610_BD_nBoot0.hex\n"
        "  kw-i2c-tool " << kOptBus << " 3 " << kOptAddr << " 0x20 " << kCmdUpgrade << " K0HB231610_BD_nBoot0.hex\n"
        "  kw-i2c-tool " << kCmdInfo << "\n";
}

static void printSensorInfo(const SensorInfo& s) {
    if (s.hwVersion == 0xFFFF) {
        cout << "硬件版本: (读取失败)\n";
    } else {
        cout << "硬件版本: " << I2CSensorProtocol::formatHwVersion(s.hwVersion)
             << " (raw=0x" << hex << s.hwVersion << dec << ")\n";
    }
    cout << "软件版本: " << I2CSensorProtocol::formatSwVersion(s.swVersion)
         << " (raw=" << s.swVersion << ")\n";
    cout << "状态寄存器: 0x" << hex << setw(2) << setfill('0') << static_cast<int>(s.status) << dec
         << " [" << (s.status & 0x01 ? "稳态" : "动态") << ", "
         << (s.status & 0x02 ? "零位" : "非零") << ", "
         << (s.status & 0x20 ? "故障" : "正常") << "]\n";
    cout << "小数点: " << static_cast<int>(s.decimalPoint)
         << "  单位: " << I2CSensorProtocol::unitName(s.unit) << "\n";
    cout << "从机地址: 0x" << hex << static_cast<int>(s.slaveAddress) << dec << "\n";
}

// 操作开头日志：总线、地址、是否 bootloader 模式
static void logOperation(int bus, int addr, bool bootloader) {
    cout << "总线 " << bus << " 地址 0x" << hex << addr << dec
         << " " << (bootloader ? "bootloader 模式" : "正常模式") << "\n";
}

// 扫描开头日志
static void logScan(int sensorAddr, int bootAddr) {
    cout << "扫描 传感器 0x" << hex << sensorAddr
         << " bootloader 0x" << bootAddr << dec << "\n";
}

int main(int argc, const char** argv) {
#ifdef _WIN32
    // 输出编码：文件永远 UTF-8，终端按控制台代码页运行时判断。
    const unsigned console_cp = consoleOutputCodePage();
    static Utf8ConsoleBuf g_cout_buf(std::cout.rdbuf(), console_cp);
    static Utf8ConsoleBuf g_cerr_buf(std::cerr.rdbuf(), console_cp);
    std::cout.rdbuf(&g_cout_buf);
    std::cerr.rdbuf(&g_cerr_buf);
#endif

    // 解析全局选项（时序参数默认与 UpgradeContext 一致），任意位置均可
    int i2cBus = cfg::kI2cBus;
    int sensorAddr = cfg::kSensorAddr;
    int bootAddr = cfg::kBootloaderAddr;
    bool bootMode = false;   // 是否显式指定了 --boot-addr（= 设备已在 bootloader）
    int bootMs = 300;
    int frameMs = 10;
    int failMs = 5;
    int busyMs = 20;
    int retryN = 20;
    vector<const char*> args;
    args.reserve(argc);
    args.push_back(argv[0]);
    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        if ((a == kOptBus || a == kOptBusShort) && i + 1 < argc) {
            i2cBus = atoi(argv[++i]);
        } else if (a == kOptAddr && i + 1 < argc) {
            sensorAddr = static_cast<int>(strtol(argv[++i], nullptr, 16));
        } else if (a == kOptBootAddr && i + 1 < argc) {
            bootAddr = static_cast<int>(strtol(argv[++i], nullptr, 16));
            bootMode = true;
        } else if (a == kOptFrameDelayMs && i + 1 < argc) {
            frameMs = atoi(argv[++i]);
        } else if (a == kOptBootDelayMs && i + 1 < argc) {
            bootMs = atoi(argv[++i]);
        } else if (a == kOptFailIntervalMs && i + 1 < argc) {
            failMs = atoi(argv[++i]);
        } else if (a == kOptBusyIntervalMs && i + 1 < argc) {
            busyMs = atoi(argv[++i]);
        } else if (a == kOptRetryCount && i + 1 < argc) {
            retryN = atoi(argv[++i]);
        } else if (a == kOptVerbose || a == kOptVerboseLong) {
            g_i2cVerbose = true;
        } else {
            args.push_back(argv[i]);
        }
    }

    if (args.size() < 2) { printUsage(); return 1; }
    string cmd = args[1];

    if (cmd == kCmdHelp || cmd == kOptHelpShort || cmd == kOptHelpLong) {
        printUsage();
        return 0;
    }

    if (cmd == kCmdSelfTest) {
        bool ok = crc::self_test();
        cout << "CRC-8/SAE-J1850 自测: " << (ok ? "通过" : "失败") << "\n";
        return ok ? 0 : 1;
    }

    try {
        if (cmd == kCmdInfo) {
            logOperation(i2cBus, sensorAddr, false);
            I2CSensor s(i2cBus, static_cast<uint8_t>(sensorAddr));   // 忽略 --boot-addr
            s.open();
            printSensorInfo(s.info());
        }
        else if (cmd == kCmdReadForce) {
            logOperation(i2cBus, sensorAddr, false);
            I2CSensor s(i2cBus, static_cast<uint8_t>(sensorAddr));   // 忽略 --boot-addr
            s.open();
            ForceReading r = s.readValue();
            cout << "raw=" << r.raw << "  力值=" << r.formatted << "\n";
        }
        else if (cmd == kCmdScan) {
            logScan(sensorAddr, bootAddr);
            std::vector<uint8_t> addrs = {static_cast<uint8_t>(sensorAddr), static_cast<uint8_t>(bootAddr)};
            auto devs = UtilsI2C::scan(addrs, static_cast<uint8_t>(bootAddr));
            cout << "发现 " << devs.size() << " 个设备:\n";
            for (auto& d : devs) {
                auto s = static_pointer_cast<I2CSensor>(d);
                cout << "  总线 " << s->bus() << "  地址 0x" << hex
                     << static_cast<int>(s->address()) << dec << "\n";
            }
        }
        else if (cmd == kCmdUpgrade) {
            if (args.size() < 3) { cerr << "缺少固件文件参数\n"; return 1; }
            FlashImage img = parseIntelHex(args[2]);
            cout << "固件映像: 0x" << hex << img.start << " - 0x" << img.end() << dec
                 << " (" << img.data.size() << " 字节)\n";

            uint8_t targetAddr = bootMode ? static_cast<uint8_t>(bootAddr) : static_cast<uint8_t>(sensorAddr);
            logOperation(i2cBus, targetAddr, bootMode);
            I2CSensor s(i2cBus, targetAddr, static_cast<uint8_t>(bootAddr));
            s.open();

            UpgradeContext ctx{img};
            ctx.bootMs = bootMs;
            ctx.frameMs = frameMs;
            ctx.failMs = failMs;
            ctx.busyMs = busyMs;
            ctx.retryN = retryN;
            ctx.process_callback = [](UpgradeStep step, size_t done, size_t total) {
                if (step == UpgradeStep::Write || step == UpgradeStep::Verify) {
                    int pct = total ? static_cast<int>(done * 100 / total) : 100;
                    cout << "\r  " << upgradeStepName(step) << " " << done << "/" << total
                         << " 字节 (" << pct << "%)" << flush;
                } else {
                    cout << "\n[" << upgradeStepName(step) << "]" << flush;
                }
            };
            bool done = s.upgrade(ctx);   // 地址==bootloader 地址时自动走 bootloader 通道
            cout << "\n";
            if (!done) {
                cout << "升级被中断（设备留在 bootloader）\n";
                return 1;
            }
            cout << "升级完成: 请重新上电传感器, 再用 `kw-i2c-tool info` 确认新版本。\n";
        }
        else {
            cerr << "未知命令: " << cmd << "\n\n";
            printUsage();
            return 1;
        }
    }
    catch (const exception& e) {
        cerr << "错误: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
