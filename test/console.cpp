#include "console.h"

// Utf8ConsoleBuf 公共实现（平台无关，转换细节委托给 utf8ToConsole）。

Utf8ConsoleBuf::Utf8ConsoleBuf(std::streambuf* sink, unsigned console_cp)
    : sink_(sink), console_cp_(console_cp) {}

std::streambuf::int_type Utf8ConsoleBuf::overflow(std::streambuf::int_type c) {
    if (c != std::streambuf::traits_type::eof()) {
        const char ch = static_cast<char>(c);
        if (sink_->sputn(&ch, 1) != 1) return std::streambuf::traits_type::eof();
    }
    return c;
}

std::streamsize Utf8ConsoleBuf::xsputn(const char* s, std::streamsize n) {
    const std::string out = utf8ToConsole(std::string(s, static_cast<size_t>(n)), console_cp_);
    sink_->sputn(out.data(), static_cast<std::streamsize>(out.size()));
    return n;
}

int Utf8ConsoleBuf::sync() { return sink_->pubsync(); }
