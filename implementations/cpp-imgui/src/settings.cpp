#include "settings.h"
#include "format.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace
{
std::string escape(const std::string& s, bool isKey)
{
    std::string out;
    for (unsigned char c : s)
    {
        if (c == '\\')
            out += "\\\\";
        else if (c < 0x20 || c == 0x7F || (isKey && c == '='))
        {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\x%02X", c);
            out += buf;
        }
        else
            out += static_cast<char>(c);
    }
    return out;
}

std::optional<std::string> unescape(const std::string& s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] != '\\')
        {
            out += s[i];
            continue;
        }
        if (i + 1 >= s.size())
            return std::nullopt;
        if (s[i + 1] == '\\')
        {
            out += '\\';
            ++i;
        }
        else if (s[i + 1] == 'x' && i + 3 < s.size())
        {
            const auto hex = s.substr(i + 2, 2);
            char* end = nullptr;
            const long v = std::strtol(hex.c_str(), &end, 16);
            if (end != hex.c_str() + 2)
                return std::nullopt;
            out += static_cast<char>(v);
            i += 3;
        }
        else
            return std::nullopt;
    }
    return out;
}

std::string listKey(const std::string& key, size_t index)
{
    return key + "[" + std::to_string(index) + "]";
}
}

std::filesystem::path Settings::defaultDirectory()
{
    std::filesystem::path base;
#if defined(_WIN32)
    wchar_t* appData = nullptr;
    size_t length = 0;
    if (_wdupenv_s(&appData, &length, L"APPDATA") == 0 && appData)
    {
        base = appData;
        std::free(appData);
    }
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"))
        base = std::filesystem::path(home) / "Library" / "Application Support";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        base = xdg;
    else if (const char* home = std::getenv("HOME"))
        base = std::filesystem::path(home) / ".config";
#endif
    if (base.empty())
        base = std::filesystem::temp_directory_path();
    return base / "openDAQ" / "Explorer";
}

std::optional<std::string> Settings::load(const std::filesystem::path& file)
{
    path_ = file;
    values_.clear();
    std::error_code ec;
    if (!std::filesystem::exists(file, ec))
        return std::nullopt;

    std::string problem;
    std::ifstream in(file, std::ios::binary);
    std::string content;
    if (!in)
        problem = "The file could not be opened.";
    else
    {
        std::stringstream ss;
        ss << in.rdbuf();
        content = ss.str();
        in.close();
        if (content.find('\0') != std::string::npos || !fmt_util::isValidUtf8(content))
            problem = "The file is not text.";
    }

    std::map<std::string, std::string> parsed;
    if (problem.empty())
    {
        std::istringstream lines(content);
        std::string line;
        int lineNo = 0;
        while (std::getline(lines, line))
        {
            ++lineNo;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line[0] == '#')
                continue;
            const size_t eq = line.find('=');
            auto key = eq == std::string::npos ? std::nullopt : unescape(line.substr(0, eq));
            auto value = eq == std::string::npos ? std::nullopt : unescape(line.substr(eq + 1));
            if (!key || !value || key->empty())
            {
                problem = "Line " + std::to_string(lineNo) + " is not a setting.";
                break;
            }
            parsed[*key] = *value;
        }
    }

    if (problem.empty())
    {
        values_ = std::move(parsed);
        return std::nullopt;
    }

    std::filesystem::path aside = file;
    aside += ".corrupt";
    std::filesystem::remove(aside, ec);
    std::filesystem::rename(file, aside, ec);
    std::string message = "The settings file could not be read and defaults are used.\n\nFile: " + fmt_util::pathText(file) +
                          "\nReason: " + problem;
    if (ec)
        message += "\nIt could not be renamed aside: " + ec.message();
    else
        message += "\nIt was renamed to: " + fmt_util::pathText(aside);
    return message;
}

bool Settings::save(std::string* error)
{
    if (path_.empty())
        return false;
    std::error_code ec;
    std::filesystem::create_directories(path_.parent_path(), ec);
    std::filesystem::path tmp = path_;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            if (error)
                *error = "Cannot write " + fmt_util::pathText(tmp);
            return false;
        }
        out << "# openDAQ Explorer settings\n";
        for (const auto& [k, v] : values_)
            out << escape(k, true) << '=' << escape(v, false) << '\n';
        out.flush();
        if (!out)
        {
            if (error)
                *error = "Cannot write " + fmt_util::pathText(tmp);
            return false;
        }
    }
    std::filesystem::rename(tmp, path_, ec);
    if (ec)
    {
        if (error)
            *error = "Cannot replace " + fmt_util::pathText(path_) + ": " + ec.message();
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

std::optional<std::string> Settings::getString(const std::string& key) const
{
    auto it = values_.find(key);
    if (it == values_.end())
        return std::nullopt;
    return it->second;
}

std::optional<long long> Settings::getInt(const std::string& key) const
{
    auto s = getString(key);
    return s ? fmt_util::parseInt(*s) : std::nullopt;
}

std::optional<double> Settings::getDouble(const std::string& key) const
{
    auto s = getString(key);
    return s ? fmt_util::parseDouble(*s) : std::nullopt;
}

std::optional<bool> Settings::getBool(const std::string& key) const
{
    auto s = getString(key);
    if (!s)
        return std::nullopt;
    if (*s == "true")
        return true;
    if (*s == "false")
        return false;
    return std::nullopt;
}

std::vector<std::string> Settings::getList(const std::string& key) const
{
    std::vector<std::string> out;
    for (size_t i = 0;; ++i)
    {
        auto it = values_.find(listKey(key, i));
        if (it == values_.end())
            break;
        out.push_back(it->second);
    }
    return out;
}

std::vector<std::string> Settings::keysWithPrefix(const std::string& prefix) const
{
    std::vector<std::string> out;
    for (auto it = values_.lower_bound(prefix); it != values_.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it)
        out.push_back(it->first);
    return out;
}

void Settings::set(const std::string& key, const std::string& value)
{
    values_[key] = value;
}

void Settings::setInt(const std::string& key, long long value)
{
    values_[key] = std::to_string(value);
}

void Settings::setDouble(const std::string& key, double value)
{
    values_[key] = fmt_util::plain(value);
}

void Settings::setBool(const std::string& key, bool value)
{
    values_[key] = value ? "true" : "false";
}

void Settings::setList(const std::string& key, const std::vector<std::string>& values)
{
    for (size_t i = 0;; ++i)
    {
        auto it = values_.find(listKey(key, i));
        if (it == values_.end())
            break;
        values_.erase(it);
    }
    for (size_t i = 0; i < values.size(); ++i)
        values_[listKey(key, i)] = values[i];
}

void Settings::remove(const std::string& key)
{
    values_.erase(key);
}
