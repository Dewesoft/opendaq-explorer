#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fmt_util
{
// Significant-figure formatting with trailing zeros stripped.
std::string sig(double v, int digits = 6);
std::string value(double v, const std::string& unit, int digits = 6);
// Absolute local time of day with millisecond precision.
std::string timeOfDay(double unixSeconds);
// Seconds and milliseconds only, for travelling time-axis ticks.
std::string secondsMillis(double unixSeconds);
std::string frequency(double hz, bool kilo, int digits = 6);
std::string level(double db, bool fullScale, int digits = 6);
// Shortest text that reads back as the same number, as typed values are shown.
std::string plain(double v);

std::optional<double> parseOrigin(const std::string& iso8601);
std::optional<long long> parseInt(const std::string& text);
std::optional<double> parseDouble(const std::string& text);
std::string trim(const std::string& s);
std::vector<std::string> split(const std::string& s, char sep);

// Round tick positions within [lo, hi]: a power of ten times one, two or five.
std::vector<double> niceTicks(double lo, double hi, int maxTicks);
double niceStep(double span, int maxTicks);

bool isValidUtf8(const std::string& s);
std::string pathText(const std::filesystem::path& p);
}
