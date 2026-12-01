#include "kw-i2c-tool/intel_hex.h"
#include <fstream>
#include <sstream>
#include <map>
#include <stdexcept>
#include <cstdio>

namespace {

int nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    throw std::runtime_error("非法 HEX 字符");
}

std::vector<uint8_t> hexToBytes(const std::string& s) {
    if (s.size() % 2 != 0)
        throw std::runtime_error("HEX 记录长度为奇数");
    std::vector<uint8_t> out;
    out.reserve(s.size() / 2);
    for (size_t i = 0; i < s.size(); i += 2)
        out.push_back(static_cast<uint8_t>((nib(s[i]) << 4) | nib(s[i + 1])));
    return out;
}

std::string hex8(uint8_t b) {
    char buf[4];
    std::snprintf(buf, sizeof buf, "%02X", b);
    return buf;
}

} // namespace

FlashImage parseIntelHexData(const std::string& content) {
    uint32_t upper16 = 0;
    std::map<uint32_t, uint8_t> bytes;
    bool eof = false;
    size_t lineNo = 0;

    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        ++lineNo;
        while (!line.empty() &&
               (line.back() == '\r' || line.back() == '\n' ||
                line.back() == ' '  || line.back() == '\t'))
            line.pop_back();
        if (line.empty()) continue;
        if (line[0] != ':')
            throw std::runtime_error("第 " + std::to_string(lineNo) + " 行不是 HEX 记录(缺 ':'): " + line);

        auto raw = hexToBytes(line.substr(1));
        if (raw.size() < 5)
            throw std::runtime_error("第 " + std::to_string(lineNo) + " 行 HEX 记录过短");

        uint8_t  count = raw[0];
        uint16_t addr  = static_cast<uint16_t>((raw[1] << 8) | raw[2]);
        uint8_t  type  = raw[3];
        if (raw.size() != static_cast<size_t>(5) + count)
            throw std::runtime_error("第 " + std::to_string(lineNo) + " 行长度与字节数不符");

        uint8_t sum = 0;
        for (auto b : raw) sum = static_cast<uint8_t>(sum + b);
        if (sum != 0)
            throw std::runtime_error("第 " + std::to_string(lineNo) + " 行校验和错误");

        switch (type) {
        case 0x00: {  // 数据记录
            uint32_t base = (upper16 << 16) | addr;
            for (uint8_t i = 0; i < count; ++i)
                bytes[base + i] = raw[4 + i];
            break;
        }
        case 0x01:   // EOF
            eof = true;
            break;
        case 0x02:   // 扩展段地址（STM32 一般不使用，忽略）
            break;
        case 0x03:   // 起始段地址（忽略）
            break;
        case 0x04:   // 扩展线性地址：设置高 16 位
            if (count != 2)
                throw std::runtime_error("扩展线性地址记录长度错误");
            upper16 = static_cast<uint16_t>((raw[4] << 8) | raw[5]);
            break;
        case 0x05:   // 起始线性地址（忽略）
            break;
        default:
            throw std::runtime_error("第 " + std::to_string(lineNo) + " 行未知记录类型 0x" + hex8(type));
        }
        if (eof) break;
    }

    if (!eof) throw std::runtime_error("HEX 文件缺少 EOF(01) 记录");
    if (bytes.empty()) throw std::runtime_error("HEX 文件没有数据");

    FlashImage img;
    img.start = bytes.begin()->first;
    uint32_t end = bytes.rbegin()->first + 1;
    img.data.assign(end - img.start, 0xFF);
    for (const auto& [a, v] : bytes)
        img.data[a - img.start] = v;
    return img;
}

FlashImage parseIntelHex(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f)
        throw std::runtime_error("无法打开文件: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    return parseIntelHexData(ss.str());
}
