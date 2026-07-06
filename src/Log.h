#pragma once
#include <fstream>
#include <mutex>
#include <string>
#include <chrono>
#include <ctime>
#include <sstream>

// Simple file logger — writes to AIOpenDAQ_log.txt next to the executable.
// Usage:  LOG("message");  or  LOG("value=" << x);
namespace AppLog {

inline std::ofstream& stream()
{
    static std::ofstream s_file;
    return s_file;
}

inline std::mutex& mtx()
{
    static std::mutex s_mtx;
    return s_mtx;
}

inline void open(const std::string &path)
{
    std::lock_guard<std::mutex> lk(mtx());
    stream().open(path, std::ios::out | std::ios::trunc);
    // Flush aggressively so partial output survives a crash
    stream() << "=== openDAQ Explorer log opened ===\n";
    stream().flush();
}

inline void write(const std::string &msg)
{
    std::lock_guard<std::mutex> lk(mtx());
    if (!stream().is_open()) return;
    // Timestamp
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&t));
    stream() << '[' << buf << "] " << msg << '\n';
    stream().flush();
}

} // namespace AppLog

#define LOG(expr) \
    do { \
        std::ostringstream _oss; \
        _oss << expr; \
        AppLog::write(_oss.str()); \
    } while(0)
