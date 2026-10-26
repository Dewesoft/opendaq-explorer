#pragma once
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

// Flat key/value store in the per-user configuration directory. Unknown keys are kept and
// written back unchanged; lists are stored as one line per element with an index suffix.
class Settings
{
public:
    static std::filesystem::path defaultDirectory();

    // Returns an error text when the file existed but could not be read at all; it has then
    // been renamed aside with a ".corrupt" suffix and the store starts empty.
    std::optional<std::string> load(const std::filesystem::path& file);
    bool save(std::string* error = nullptr);

    std::optional<std::string> getString(const std::string& key) const;
    std::optional<long long> getInt(const std::string& key) const;
    std::optional<double> getDouble(const std::string& key) const;
    std::optional<bool> getBool(const std::string& key) const;
    std::vector<std::string> getList(const std::string& key) const;
    std::vector<std::string> keysWithPrefix(const std::string& prefix) const;

    void set(const std::string& key, const std::string& value);
    void setInt(const std::string& key, long long value);
    void setDouble(const std::string& key, double value);
    void setBool(const std::string& key, bool value);
    void setList(const std::string& key, const std::vector<std::string>& values);
    void remove(const std::string& key);

private:
    std::filesystem::path path_;
    std::map<std::string, std::string> values_;
};
