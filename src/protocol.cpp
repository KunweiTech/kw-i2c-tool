#include "kw-i2c-tool/protocol.h"
#include <sstream>
#include <iomanip>

std::string I2CSensorProtocol::formatHwVersion(uint16_t hw) {
    char letter = static_cast<char>(hw >> 8);
    if (letter < 'A' || letter > 'Z') letter = '?';
    std::ostringstream oss;
    oss << letter << std::setw(2) << std::setfill('0') << (hw & 0xFF);
    return oss.str();
}

std::string I2CSensorProtocol::formatSwVersion(uint16_t sw) {
    std::ostringstream oss;
    oss << (sw / 1000) << '.' << (sw / 100) % 10 << '.' << (sw / 10) % 10 << '.' << sw % 10;
    return oss.str();
}

const char* I2CSensorProtocol::unitName(uint8_t unit) {
    static const char* kUnits[] = {"kg", "g", "N"};
    return unit <= 2 ? kUnits[unit] : "?";
}

std::string I2CSensorProtocol::formatForceValue(int32_t raw, uint8_t dp) {
    bool neg = raw < 0;
    uint32_t v = neg ? static_cast<uint32_t>(-static_cast<int64_t>(raw))
                     : static_cast<uint32_t>(raw);
    std::string s = std::to_string(v);
    if (dp > 0) {
        if (s.size() <= dp)
            s = std::string(dp + 1 - s.size(), '0') + s;
        s.insert(s.size() - dp, ".");
    }
    if (neg) s = "-" + s;
    return s;
}

std::string I2CSensorProtocol::formatForce(int32_t raw, uint8_t dp, uint8_t unit) {
    return formatForceValue(raw, dp) + unitName(unit);
}
