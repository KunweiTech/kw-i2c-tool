#include "kw-i2c-tool/crc8.h"

namespace crc {

uint8_t crc8(const uint8_t* data, size_t len) {
    uint8_t c = 0xFF;  // init
    for (size_t i = 0; i < len; ++i) {
        c ^= data[i];
        for (int b = 0; b < 8; ++b) {
            if (c & 0x80)
                c = static_cast<uint8_t>((c << 1) ^ 0x1D);
            else
                c = static_cast<uint8_t>(c << 1);
        }
    }
    return static_cast<uint8_t>(c ^ 0xFF);  // xorout
}

bool self_test() {
    const uint8_t s[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    return crc8(s, sizeof(s)) == 0x4B;
}

} // namespace crc
