// Linux 实现：终端是 UTF-8，无需转换。
// 整个文件用 #ifndef _WIN32 守卫，跨平台编译为空。
#ifndef _WIN32

#include "console.h"

std::string utf8ToConsole(const std::string& utf8, unsigned /*console_cp*/) { return utf8; }

#endif  // !_WIN32
