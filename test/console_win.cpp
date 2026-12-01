// Windows 实现：UTF-8 → 控制台代码页转换。
// 整个文件用 #ifdef _WIN32 守卫，跨平台编译为空。
#ifdef _WIN32

#include "console.h"
#include <windows.h>

std::string encodeConvert(const std::string& str, unsigned src_cp, unsigned dst_cp) {
    if (str.empty() || src_cp == dst_cp) return str;
    const int wide_len = MultiByteToWideChar(src_cp, 0, str.c_str(), (int)str.size(), nullptr, 0);
    if (wide_len <= 0) return str;
    std::wstring wide(wide_len, L'\0');
    MultiByteToWideChar(src_cp, 0, str.c_str(), (int)str.size(), wide.data(), wide_len);

    const int mb_len = WideCharToMultiByte(dst_cp, 0, wide.data(), wide_len, nullptr, 0, nullptr, nullptr);
    if (mb_len <= 0) return str;
    std::string out(mb_len, '\0');
    WideCharToMultiByte(dst_cp, 0, wide.data(), wide_len, out.data(), mb_len, nullptr, nullptr);
    return out;
}

unsigned consoleOutputCodePage() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode))
        return GetConsoleOutputCP();
    return 0;
}

std::string utf8ToConsole(const std::string& utf8, unsigned console_cp) {
    if (console_cp == 0 || console_cp == CP_UTF8) return utf8;
    return encodeConvert(utf8, CP_UTF8, console_cp);
}

#endif  // _WIN32
