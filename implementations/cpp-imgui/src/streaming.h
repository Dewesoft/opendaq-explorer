#pragma once
#include "sdk_util.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class ReaderKind
{
    TimeSeries,
    Value
};

// What the refresh reads from a signal's descriptor and its domain signal's descriptor.
struct DescriptorInfo
{
    bool present = false;
    daq::SampleType sampleType = daq::SampleType::Undefined;
    size_t dimensions = 0;
    bool hasDomain = false;
    std::string unit;
    bool hasRange = false;
    double rangeLow = 0.0;
    double rangeHigh = 0.0;
    double tickResolution = 0.0;
    double origin = 0.0;
    std::string dimensionName;
    std::string dimensionUnit;
    std::vector<double> dimensionValues;
    std::vector<std::string> dimensionLabels;

    // The positive test for a time-series reader: a domain signal, no dimensions and a numeric
    // scalar sample type. Everything else gets a value reader.
    ReaderKind kind() const
    {
        return hasDomain && dimensions == 0 && sdk::isNumericScalar(sampleType) ? ReaderKind::TimeSeries
                                                                                : ReaderKind::Value;
    }
    bool isArray() const
    {
        return dimensions == 1 && sdk::isNumericScalar(sampleType);
    }
    std::string readerKey() const;
    double fullScale() const;
};

// State shared between one reader thread and the interface thread, always under its mutex.
struct FeedShared
{
    std::mutex lock;
    std::condition_variable cv;
    std::vector<double> times;
    std::vector<double> values;
    bool jump = false;
    double tickResolution = 0.0;
    double origin = 0.0;
    bool haveTick = false;
    long long previousTick = 0;
    bool eventSeen = false;
    int eventCount = 0;
    bool invalidated = false;
    bool failed = false;
    std::string failure;
    unsigned long long valueSeq = 0;
    std::vector<std::string> valueLines;
    bool valueHasTime = false;
    double valueTime = 0.0;
    std::vector<double> arrayValues;
    unsigned long long dataSignals = 0;
    std::string unit;
    std::atomic<bool> stop{false};
    bool done = false;
};

struct ReaderHandle
{
    std::shared_ptr<FeedShared> shared;
    std::thread thread;
    daq::SignalPtr signal;
    std::string signalId;
};

// Joins stopped readers off the interface thread, each with a bound, then releases the signal.
class Reaper
{
public:
    explicit Reaper(std::function<void()> wake);
    void retire(std::unique_ptr<ReaderHandle> reader);
    std::vector<std::string> drainMessages();
    void shutdown(std::chrono::milliseconds bound);

private:
    void run();
    std::function<void()> wake_;
    std::mutex lock_;
    std::condition_variable cv_;
    std::deque<std::unique_ptr<ReaderHandle>> queue_;
    std::vector<std::string> messages_;
    bool stopping_ = false;
    bool shuttingDown_ = false;
    std::thread thread_;
};

struct RollingWindow
{
    std::deque<double> t;
    std::deque<double> v;
    double minV = 0.0;
    double maxV = 0.0;
    bool extremesDirty = false;

    void clear();
    void append(const std::vector<double>& times, const std::vector<double>& values, double history);
    void evict(double history);
    void extremes(double& lo, double& hi);
};

struct Spectrum
{
    std::deque<double> input;
    size_t sinceLast = 0;
    std::vector<float> levels;
    double nyquist = 0.0;
    bool fullScale = true;
    int peak = -1;
    size_t lines = 1024;

    size_t windowSize() const
    {
        return lines * 2;
    }
    void clear();
    void setLines(size_t value);
    void push(const std::vector<double>& values);
    bool compute(double rate, double fullScaleValue, bool hasFullScale);
};

struct FeedSpec
{
    std::string consumer;
    std::string id;
    std::string name;
    daq::SignalPtr signal;
    DescriptorInfo descriptor;
    double history = 1.0;
    size_t lines = 1024;
    bool spectrum = false;
};

struct Feed
{
    std::string consumer;
    std::string id;
    std::string name;
    daq::SignalPtr signal;
    DescriptorInfo descriptor;
    std::string readerKey;
    std::unique_ptr<ReaderHandle> reader;
    ReaderKind kind = ReaderKind::TimeSeries;
    double history = 1.0;
    bool wantSpectrum = false;

    RollingWindow window;
    std::deque<double> rateTimes;
    double rate = 0.0;
    Spectrum spectrum;
    double lastDataAt = -1.0;
    bool receivedAny = false;

    bool failed = false;
    std::string failure;
    bool hasValue = false;
    std::vector<std::string> valueLines;
    bool valueHasTime = false;
    double valueTime = 0.0;
    std::vector<double> arrayValues;
    unsigned long long lastValueSeq = 0;
};

class ReaderPool
{
public:
    ReaderPool(std::function<void()> wake, daq::TypeManagerPtr typeManager);
    void reconcile(const std::vector<FeedSpec>& specs);
    Feed* find(const std::string& consumer, const std::string& id);
    void drain(double now);
    bool anyStreaming(double now) const;
    std::vector<std::string> drainMessages();
    void shutdown();
    // True once after any reader saw a descriptor event since the last call.
    bool takeDescriptorEvents();

private:
    void start(Feed& feed);
    void stop(Feed& feed);
    void clearData(Feed& feed);
    static std::string key(const std::string& consumer, const std::string& id)
    {
        return consumer + '\x1f' + id;
    }

    std::function<void()> wake_;
    daq::TypeManagerPtr typeManager_;
    Reaper reaper_;
    std::map<std::string, std::unique_ptr<Feed>> feeds_;
    bool descriptorEvents_ = false;
};

// Formats a last value by kind, one entry per displayed line.
std::vector<std::string> formatLastValue(const daq::BaseObjectPtr& value, const std::string& unit);
