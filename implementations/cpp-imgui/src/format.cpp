#include "format.h"
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace fmt_util
{
std::string sig(double v, int digits)
{
    if (std::isnan(v))
        return "NaN";
    if (std::isinf(v))
        return v > 0 ? "inf" : "-inf";
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*g", digits, v);
    std::string s = buf;
    if (s == "-0")
        s = "0";
    return s;
}

std::string value(double v, const std::string& unit, int digits)
{
    std::string s = sig(v, digits);
    if (!unit.empty())
        s += " " + unit;
    return s;
}

static std::tm localTm(std::time_t t)
{
    std::tm out{};
#ifdef _WIN32
    localtime_s(&out, &t);
#else
    localtime_r(&t, &out);
#endif
    return out;
}

static void splitSeconds(double unixSeconds, std::time_t& whole, int& millis)
{
    double fl = std::floor(unixSeconds);
    millis = static_cast<int>(std::lround((unixSeconds - fl) * 1000.0));
    if (millis >= 1000)
    {
        millis -= 1000;
        fl += 1.0;
    }
    whole = static_cast<std::time_t>(fl);
}

std::string timeOfDay(double unixSeconds)
{
    std::time_t whole;
    int millis;
    splitSeconds(unixSeconds, whole, millis);
    std::tm tm = localTm(whole);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min, tm.tm_sec, millis);
    return buf;
}

std::string secondsMillis(double unixSeconds)
{
    std::time_t whole;
    int millis;
    splitSeconds(unixSeconds, whole, millis);
    std::tm tm = localTm(whole);
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d.%03d", tm.tm_sec, millis);
    return buf;
}

std::string frequency(double hz, bool kilo, int digits)
{
    return kilo ? value(hz / 1000.0, "kHz", digits) : value(hz, "Hz", digits);
}

std::string level(double db, bool fullScale, int digits)
{
    return value(db, fullScale ? "dBFS" : "dB", digits);
}

std::string plain(double v)
{
    const double mag = std::abs(v);
    const bool fixedReadable = mag == 0.0 || (mag >= 1e-4 && mag < 1e15);
    for (int digits = 1; digits <= 17; ++digits)
    {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.*g", digits, v);
        const std::string s = buf;
        if (std::strtod(buf, nullptr) == v && !(fixedReadable && s.find('e') != std::string::npos))
            return s == "-0" ? "0" : s;
    }
    return sig(v, 17);
}

static long long daysFromCivil(long long y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

std::optional<double> parseOrigin(const std::string& text)
{
    const std::string s = trim(text);
    if (s.size() < 10)
        return std::nullopt;
    auto num = [&](size_t pos, size_t len, int& out) {
        if (pos + len > s.size())
            return false;
        out = 0;
        for (size_t i = pos; i < pos + len; ++i)
        {
            if (!std::isdigit(static_cast<unsigned char>(s[i])))
                return false;
            out = out * 10 + (s[i] - '0');
        }
        return true;
    };
    int y, mo, d, h = 0, mi = 0, se = 0;
    if (!num(0, 4, y) || s[4] != '-' || !num(5, 2, mo) || s[7] != '-' || !num(8, 2, d))
        return std::nullopt;
    size_t pos = 10;
    double frac = 0.0;
    double offset = 0.0;
    if (pos < s.size() && (s[pos] == 'T' || s[pos] == ' '))
    {
        if (!num(pos + 1, 2, h) || s[pos + 3] != ':' || !num(pos + 4, 2, mi))
            return std::nullopt;
        pos += 6;
        if (pos < s.size() && s[pos] == ':')
        {
            if (!num(pos + 1, 2, se))
                return std::nullopt;
            pos += 3;
        }
        if (pos < s.size() && (s[pos] == '.' || s[pos] == ','))
        {
            ++pos;
            double scale = 0.1;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos])))
            {
                frac += (s[pos] - '0') * scale;
                scale /= 10.0;
                ++pos;
            }
        }
        if (pos < s.size())
        {
            if (s[pos] == 'Z' || s[pos] == 'z')
                ++pos;
            else if (s[pos] == '+' || s[pos] == '-')
            {
                const int sign = s[pos] == '-' ? -1 : 1;
                int oh = 0, om = 0;
                if (!num(pos + 1, 2, oh))
                    return std::nullopt;
                pos += 3;
                if (pos < s.size() && s[pos] == ':')
                    ++pos;
                if (pos + 2 <= s.size() && num(pos, 2, om))
                    pos += 2;
                offset = sign * (oh * 3600.0 + om * 60.0);
            }
        }
    }
    if (pos != s.size() || mo < 1 || mo > 12 || d < 1 || d > 31)
        return std::nullopt;
    const long long days = daysFromCivil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d));
    return static_cast<double>(days) * 86400.0 + h * 3600.0 + mi * 60.0 + se + frac - offset;
}

std::string trim(const std::string& s)
{
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b])))
        ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
        --e;
    return s.substr(b, e - b);
}

std::optional<long long> parseInt(const std::string& text)
{
    const std::string s = trim(text);
    if (s.empty())
        return std::nullopt;
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    if (errno != 0 || end != s.c_str() + s.size())
        return std::nullopt;
    return v;
}

std::optional<double> parseDouble(const std::string& text)
{
    const std::string s = trim(text);
    if (s.empty())
        return std::nullopt;
    char* end = nullptr;
    errno = 0;
    const double v = std::strtod(s.c_str(), &end);
    if (errno == ERANGE || end != s.c_str() + s.size() || std::isnan(v))
        return std::nullopt;
    return v;
}

std::vector<std::string> split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (true)
    {
        const size_t p = s.find(sep, start);
        if (p == std::string::npos)
        {
            out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return out;
}

double niceStep(double span, int maxTicks)
{
    if (!(span > 0.0) || maxTicks < 1)
        return 1.0;
    const double raw = span / maxTicks;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    for (double m : {1.0, 2.0, 5.0, 10.0})
        if (m * mag >= raw)
            return m * mag;
    return 10.0 * mag;
}

std::vector<double> niceTicks(double lo, double hi, int maxTicks)
{
    std::vector<double> ticks;
    if (!(hi > lo))
        return ticks;
    const double step = niceStep(hi - lo, maxTicks);
    const double first = std::ceil(lo / step - 1e-9) * step;
    for (double t = first; t <= hi + step * 1e-9 && ticks.size() < 64; t += step)
        ticks.push_back(std::abs(t) < step * 1e-9 ? 0.0 : t);
    return ticks;
}

std::string pathText(const std::filesystem::path& p)
{
    const auto u8 = p.u8string();
    return std::string(u8.begin(), u8.end());
}

bool isValidUtf8(const std::string& s)
{
    size_t i = 0;
    while (i < s.size())
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        int extra = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : -1;
        if (extra < 0 || i + extra >= s.size())
            return false;
        for (int k = 1; k <= extra; ++k)
            if ((static_cast<unsigned char>(s[i + k]) >> 6) != 0x2)
                return false;
        i += extra + 1;
    }
    return true;
}
}
