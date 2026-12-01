#pragma once
#include <cstdint>
#include <vector>
#include <string>

// 解析后的连续 flash 映像（空洞已用 0xFF 填充，即擦除态）
struct FlashImage {
    uint32_t start = 0;             // 最低写入地址
    std::vector<uint8_t> data;      // [start, start+size)
    uint32_t end() const { return start + static_cast<uint32_t>(data.size()); }
};

// 解析 Intel HEX 文件
FlashImage parseIntelHex(const std::string& path);

// 解析 Intel HEX 文本内容（供测试/复用）
FlashImage parseIntelHexData(const std::string& content);
