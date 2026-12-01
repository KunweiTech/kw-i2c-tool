#pragma once
#include <cstddef>
#include <cstdint>

namespace crc {

// CRC-8/SAE-J1850：多项式 x^8+x^4+x^3+x^2+1 (0x1D)，init 0xFF，xorout 0xFF，输入/输出不反转。
// 与传感器 PDF 中 CRC0/CRC1/CRC2 规格一致。
uint8_t crc8(const uint8_t* data, size_t len);

// 自测向量："123456789" -> 0x4B
bool self_test();

} // namespace crc
