#pragma once
//
// StartupTrace — a tiny, dependency-free startup profiler.
//
// Writes one line per stage to "startup_trace.txt" located NEXT TO THE EXE
// (absolute path, independent of the current working directory), flushing after
// every line so the last stage reached survives a hang or hard crash.
//
// Each line carries the elapsed milliseconds since the first TRACE() call, so
// the file doubles as a coarse profiler: a large gap before a missing next line
// is exactly where startup stalls.
//
//   TRACE("main: enter");
//   ... work ...
//   TRACE("main: after QApplication ctor");
//
#include <windows.h>
#include <fstream>
#include <chrono>
#include <string>

namespace StartupTrace {

inline std::chrono::steady_clock::time_point& t0()
{
    static auto s = std::chrono::steady_clock::now();
    return s;
}

inline std::string exeDir()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring w(buf, n ? n : 0);
    auto pos = w.find_last_of(L"\\/");
    std::wstring dir = (pos == std::wstring::npos) ? L"." : w.substr(0, pos);
    // Paths here are plain ASCII; narrow them directly.
    return std::string(dir.begin(), dir.end());
}

inline std::ofstream& stream()
{
    static std::ofstream s(exeDir() + "\\startup_trace.txt",
                           std::ios::out | std::ios::trunc);
    return s;
}

inline void mark(const char* msg)
{
    auto now = std::chrono::steady_clock::now();
    auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(now - t0()).count();
    stream() << "[" << ms << " ms] " << msg << '\n';
    stream().flush();
}

} // namespace StartupTrace

#define TRACE(msg) ::StartupTrace::mark(msg)
