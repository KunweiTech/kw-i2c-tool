#pragma once
#include <string>
#include <streambuf>

// 输出编码策略（应用层，仅 CLI 使用）：
// - 输出到文件/管道（stdout 被重定向，无控制台）：永远保持 UTF-8，不做转换。
// - 输出到终端：运行时检测控制台输出代码页 GetConsoleOutputCP()，把 UTF-8 转成该代码页。
//   例如 cmd 默认 936(GBK) -> 转 GBK；Windows Terminal / chcp 65001 -> 保持 UTF-8。
// 实现见 console.cpp（公共）/ console_win.cpp / console_linux.cpp。

// UTF-8 -> 控制台编码。console_cp==0（重定向到文件）或已经是 UTF-8 时原样返回。
std::string utf8ToConsole(const std::string& utf8, unsigned console_cp);

// 包一层 streambuf，把流过它的 UTF-8 文本按 console_cp 转换后写到原始 sink。
class Utf8ConsoleBuf : public std::streambuf {
public:
    Utf8ConsoleBuf(std::streambuf* sink, unsigned console_cp);

    int_type overflow(int_type c) override;
    std::streamsize xsputn(const char* s, std::streamsize n) override;
    int sync() override;

private:
    std::streambuf* sink_;
    unsigned console_cp_;
};

#ifdef _WIN32
// 通用编码转换：src 代码页 -> dst 代码页（经 wstring 中转）。src==dst 或失败时原样返回。
std::string encodeConvert(const std::string& str, unsigned src_cp, unsigned dst_cp);
// 检测当前 stdout 关联的控制台输出代码页；stdout 被重定向（无控制台）时返回 0。
unsigned consoleOutputCodePage();
#endif
