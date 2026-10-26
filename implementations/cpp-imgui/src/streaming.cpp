#include "streaming.h"
#include "format.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>

namespace
{
constexpr size_t kChunk = 8192;
constexpr size_t kPendingCap = 1 << 20;
constexpr size_t kWindowCap = 1 << 22;
constexpr double kPi = 3.14159265358979323846;

void finish(const std::shared_ptr<FeedShared>& sh)
{
    std::lock_guard lock(sh->lock);
    sh->done = true;
    sh->cv.notify_all();
}

void fail(const std::shared_ptr<FeedShared>& sh, const std::string& message, const std::function<void()>& wake)
{
    {
        std::lock_guard lock(sh->lock);
        sh->failed = true;
        sh->failure = message;
    }
    wake();
}

void timeSeriesMain(std::shared_ptr<FeedShared> sh, daq::SignalPtr signal, std::function<void()> wake)
{
    {
        daq::StreamReaderPtr reader;
        std::string error;
        if (!sdk::guard(
                [&] {
                    reader = daq::StreamReader(signal, daq::SampleType::Float64, daq::SampleType::Int64,
                                               daq::ReadMode::Scaled, daq::ReadTimeoutType::Any);
                },
                error))
        {
            fail(sh, error, wake);
            finish(sh);
            return;
        }
        signal.release();
        std::vector<double> values(kChunk);
        std::vector<int64_t> ticks(kChunk);
        while (!sh->stop)
        {
            size_t count = kChunk;
            daq::ReadStatus status = daq::ReadStatus::Ok;
            bool valid = true;
            if (!sdk::guard(
                    [&] {
                        auto st = reader.readWithDomain(values.data(), ticks.data(), &count, 100);
                        status = st.getReadStatus();
                        valid = st.getValid();
                    },
                    error))
            {
                fail(sh, error, wake);
                break;
            }
            if (status == daq::ReadStatus::Event)
            {
                std::lock_guard lock(sh->lock);
                // The first event is the descriptor every new reader receives; only later ones mean a change.
                if (++sh->eventCount > 1)
                    sh->eventSeen = true;
                if (!valid)
                    sh->invalidated = true;
            }
            else if (status == daq::ReadStatus::Fail)
            {
                fail(sh, "The stream reader reported a failed read.", wake);
                break;
            }
            if (count > 0)
            {
                std::lock_guard lock(sh->lock);
                for (size_t i = 0; i < count; ++i)
                {
                    const long long tick = ticks[i];
                    if (sh->haveTick && tick < sh->previousTick)
                    {
                        sh->jump = true;
                        sh->times.clear();
                        sh->values.clear();
                    }
                    sh->previousTick = tick;
                    sh->haveTick = true;
                    sh->times.push_back(sh->origin + static_cast<double>(tick) * sh->tickResolution);
                    sh->values.push_back(values[i]);
                }
                if (sh->times.size() > kPendingCap)
                {
                    const size_t drop = sh->times.size() - kPendingCap;
                    sh->times.erase(sh->times.begin(), sh->times.begin() + static_cast<std::ptrdiff_t>(drop));
                    sh->values.erase(sh->values.begin(), sh->values.begin() + static_cast<std::ptrdiff_t>(drop));
                }
            }
            if (count > 0 || status == daq::ReadStatus::Event)
                wake();
            if (!valid)
                break;
        }
    }
    finish(sh);
}

size_t sampleSize(daq::SampleType type)
{
    switch (type)
    {
        case daq::SampleType::Float32:
        case daq::SampleType::UInt32:
        case daq::SampleType::Int32: return 4;
        case daq::SampleType::Float64:
        case daq::SampleType::UInt64:
        case daq::SampleType::Int64: return 8;
        case daq::SampleType::UInt16:
        case daq::SampleType::Int16: return 2;
        case daq::SampleType::UInt8:
        case daq::SampleType::Int8: return 1;
        default: return 0;
    }
}

double readNumber(const unsigned char* p, daq::SampleType type)
{
    switch (type)
    {
        case daq::SampleType::Float32: { float v; std::memcpy(&v, p, 4); return v; }
        case daq::SampleType::Float64: { double v; std::memcpy(&v, p, 8); return v; }
        case daq::SampleType::UInt8: return *p;
        case daq::SampleType::Int8: return static_cast<int8_t>(*p);
        case daq::SampleType::UInt16: { uint16_t v; std::memcpy(&v, p, 2); return v; }
        case daq::SampleType::Int16: { int16_t v; std::memcpy(&v, p, 2); return v; }
        case daq::SampleType::UInt32: { uint32_t v; std::memcpy(&v, p, 4); return v; }
        case daq::SampleType::Int32: { int32_t v; std::memcpy(&v, p, 4); return v; }
        case daq::SampleType::UInt64: { uint64_t v; std::memcpy(&v, p, 8); return static_cast<double>(v); }
        case daq::SampleType::Int64: { int64_t v; std::memcpy(&v, p, 8); return static_cast<double>(v); }
        default: return 0.0;
    }
}

void decodeLast(const daq::DataPacketPtr& packet, const daq::TypeManagerPtr& typeManager, FeedShared& out,
                std::vector<std::string>& lines, std::vector<double>& array, bool& hasTime, double& time)
{
    const auto descriptor = packet.getDataDescriptor();
    const auto type = descriptor.getSampleType();
    const size_t count = packet.getSampleCount();
    const auto dims = descriptor.getDimensions();
    const size_t dimCount = dims.assigned() ? dims.getCount() : 0;
    const std::string unit = sdk::unitSymbol(descriptor.getUnit());
    if (dimCount == 1 && sdk::isNumericScalar(type))
    {
        const size_t elem = sampleSize(type);
        const size_t bytesPerSample = descriptor.getSampleSize();
        const auto* data = static_cast<const unsigned char*>(packet.getData());
        if (elem > 0 && bytesPerSample >= elem && data)
        {
            const size_t n = bytesPerSample / elem;
            const unsigned char* last = data + (count - 1) * bytesPerSample;
            array.resize(n);
            for (size_t i = 0; i < n; ++i)
                array[i] = readNumber(last + i * elem, type);
        }
    }
    else if (type == daq::SampleType::Binary)
    {
        const auto* data = static_cast<const char*>(packet.getData());
        const size_t size = count > 0 ? packet.getDataSize() / count : 0;
        std::string text(data ? data + (count - 1) * size : "", data ? size : 0);
        lines = {fmt_util::isValidUtf8(text) ? text : std::to_string(size) + " bytes"};
    }
    else
        lines = formatLastValue(packet.getLastValue(typeManager), unit);

    const auto domain = packet.getDomainPacket();
    if (domain.assigned() && domain.getSampleCount() > 0)
    {
        const daq::BaseObjectPtr tick = domain.getLastValue();
        if (tick.assigned())
        {
            std::lock_guard lock(out.lock);
            time = out.origin + static_cast<double>(static_cast<int64_t>(tick)) * out.tickResolution;
            hasTime = true;
        }
    }
}

void valueMain(std::shared_ptr<FeedShared> sh, daq::SignalPtr signal, daq::TypeManagerPtr typeManager,
               std::function<void()> wake)
{
    {
        daq::PacketReaderPtr reader;
        std::string error;
        std::weak_ptr<FeedShared> weak = sh;
        if (!sdk::guard(
                [&] {
                    reader = daq::PacketReader(signal);
                    reader.setOnDataAvailable(daq::Procedure([weak] {
                        if (auto s = weak.lock())
                        {
                            std::lock_guard lock(s->lock);
                            ++s->dataSignals;
                            s->cv.notify_all();
                        }
                    }));
                },
                error))
        {
            fail(sh, error, wake);
            finish(sh);
            return;
        }
        signal.release();
        unsigned long long seen = 0;
        while (!sh->stop)
        {
            {
                std::lock_guard lock(sh->lock);
                seen = sh->dataSignals;
            }
            daq::DataPacketPtr last;
            bool event = false;
            if (!sdk::guard(
                    [&] {
                        for (const auto& item : sdk::listItems(reader.readAll()))
                        {
                            const auto packet = item.asPtrOrNull<daq::IPacket>();
                            if (!packet.assigned())
                                continue;
                            if (packet.getType() == daq::PacketType::Event)
                                event = true;
                            else if (packet.getType() == daq::PacketType::Data)
                            {
                                auto data = packet.asPtrOrNull<daq::IDataPacket>();
                                if (data.assigned() && data.getSampleCount() > 0)
                                    last = data;
                            }
                        }
                    },
                    error))
            {
                fail(sh, error, wake);
                break;
            }
            if (event)
            {
                std::lock_guard lock(sh->lock);
                if (++sh->eventCount > 1)
                    sh->eventSeen = true;
            }
            if (last.assigned())
            {
                std::vector<std::string> lines;
                std::vector<double> array;
                bool hasTime = false;
                double time = 0.0;
                if (!sdk::guard([&] { decodeLast(last, typeManager, *sh, lines, array, hasTime, time); }, error))
                    lines = {"<" + error + ">"};
                std::lock_guard lock(sh->lock);
                sh->valueLines = std::move(lines);
                sh->arrayValues = std::move(array);
                sh->valueHasTime = hasTime;
                sh->valueTime = time;
                ++sh->valueSeq;
            }
            if (event || last.assigned())
                wake();
            std::unique_lock lock(sh->lock);
            sh->cv.wait(lock, [&] { return sh->stop.load() || sh->dataSignals != seen; });
        }
        if (reader.assigned())
            sdk::guard([&] { reader.setOnDataAvailable(nullptr); }, error);
    }
    finish(sh);
}

void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * kPi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
}

std::string DescriptorInfo::readerKey() const
{
    if (!present)
        return std::string();
    return std::to_string(static_cast<int>(sampleType)) + "/" + std::to_string(dimensions) + "/" +
           (hasDomain ? "d" : "-");
}

double DescriptorInfo::fullScale() const
{
    return std::max(std::abs(rangeLow), std::abs(rangeHigh));
}

std::vector<std::string> formatLastValue(const daq::BaseObjectPtr& value, const std::string& unit)
{
    if (!value.assigned())
        return {"—"};
    switch (value.getCoreType())
    {
        case daq::ctFloat: return {fmt_util::value(static_cast<double>(value), unit)};
        case daq::ctInt: return {fmt_util::value(static_cast<double>(static_cast<int64_t>(value)), unit)};
        case daq::ctBool: return {static_cast<bool>(value) ? "True" : "False"};
        case daq::ctString: return {value.asPtr<daq::IString>().toStdString()};
        case daq::ctComplexNumber:
        {
            auto c = value.asPtrOrNull<daq::IComplexNumber>();
            if (c.assigned())
                return {fmt_util::sig(c.getReal()) + " + " + fmt_util::sig(c.getImaginary()) + " i"};
            break;
        }
        case daq::ctStruct:
        {
            auto s = value.asPtrOrNull<daq::IStruct>();
            if (!s.assigned())
                break;
            std::vector<std::string> lines;
            const auto names = sdk::listItems(s.getFieldNames());
            const auto values = sdk::listItems(s.getFieldValues());
            for (size_t i = 0; i < names.size(); ++i)
            {
                const auto field = formatLastValue(i < values.size() ? values[i] : daq::BaseObjectPtr(), "");
                std::string joined;
                for (size_t k = 0; k < field.size(); ++k)
                    joined += (k ? ", " : "") + field[k];
                lines.push_back(sdk::toText(names[i]) + ": " + joined);
            }
            return lines;
        }
        default: break;
    }
    if (auto range = value.asPtrOrNull<daq::IRange>(); range.assigned())
        return {fmt_util::sig(static_cast<double>(range.getLowValue())) + " … " +
                fmt_util::sig(static_cast<double>(range.getHighValue())) + (unit.empty() ? "" : " " + unit)};
    return {sdk::toText(value)};
}

Reaper::Reaper(std::function<void()> wake)
    : wake_(std::move(wake))
{
    thread_ = std::thread([this] { run(); });
}

void Reaper::retire(std::unique_ptr<ReaderHandle> reader)
{
    {
        std::lock_guard lock(reader->shared->lock);
        reader->shared->stop = true;
        reader->shared->cv.notify_all();
    }
    {
        std::lock_guard lock(lock_);
        queue_.push_back(std::move(reader));
    }
    cv_.notify_one();
}

std::vector<std::string> Reaper::drainMessages()
{
    std::lock_guard lock(lock_);
    std::vector<std::string> out;
    out.swap(messages_);
    return out;
}

void Reaper::run()
{
    while (true)
    {
        std::unique_ptr<ReaderHandle> reader;
        {
            std::unique_lock lock(lock_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty())
                break;
            reader = std::move(queue_.front());
            queue_.pop_front();
        }
        bool joined;
        {
            std::unique_lock lock(reader->shared->lock);
            joined = reader->shared->cv.wait_for(lock, std::chrono::seconds(2), [&] { return reader->shared->done; });
        }
        if (joined)
            reader->thread.join();
        else
        {
            reader->thread.detach();
            std::lock_guard lock(lock_);
            if (!shuttingDown_)
            {
                messages_.push_back("The reader for signal " + reader->signalId +
                                    " did not stop within 2 seconds and was abandoned.");
                wake_();
            }
        }
        reader->signal.release();
    }
}

void Reaper::shutdown(std::chrono::milliseconds bound)
{
    {
        std::lock_guard lock(lock_);
        stopping_ = true;
        shuttingDown_ = true;
    }
    cv_.notify_all();
    const auto deadline = std::chrono::steady_clock::now() + bound;
    while (std::chrono::steady_clock::now() < deadline)
    {
        {
            std::lock_guard lock(lock_);
            if (queue_.empty())
                break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    thread_.detach();
}

void RollingWindow::clear()
{
    t.clear();
    v.clear();
    extremesDirty = false;
}

void RollingWindow::append(const std::vector<double>& times, const std::vector<double>& values, double history)
{
    for (size_t i = 0; i < times.size(); ++i)
    {
        if (t.empty())
        {
            minV = maxV = values[i];
            extremesDirty = false;
        }
        else if (!extremesDirty)
        {
            minV = std::min(minV, values[i]);
            maxV = std::max(maxV, values[i]);
        }
        t.push_back(times[i]);
        v.push_back(values[i]);
    }
    evict(history);
}

void RollingWindow::evict(double history)
{
    if (t.empty())
        return;
    const double cutoff = t.back() - history;
    while (!t.empty() && (t.front() < cutoff || t.size() > kWindowCap))
    {
        if (v.front() <= minV || v.front() >= maxV)
            extremesDirty = true;
        t.pop_front();
        v.pop_front();
    }
}

void RollingWindow::extremes(double& lo, double& hi)
{
    if (extremesDirty && !v.empty())
    {
        auto [mn, mx] = std::minmax_element(v.begin(), v.end());
        minV = *mn;
        maxV = *mx;
        extremesDirty = false;
    }
    lo = minV;
    hi = maxV;
}

void Spectrum::clear()
{
    input.clear();
    sinceLast = 0;
    levels.clear();
    peak = -1;
}

void Spectrum::setLines(size_t value)
{
    if (value == lines)
        return;
    lines = value;
    while (input.size() > windowSize())
        input.pop_front();
    sinceLast = 0;
}

void Spectrum::push(const std::vector<double>& values)
{
    for (double v : values)
        input.push_back(v);
    while (input.size() > windowSize())
        input.pop_front();
    sinceLast += values.size();
}

bool Spectrum::compute(double rate, double fullScaleValue, bool hasFullScale)
{
    const size_t n = windowSize();
    if (input.size() < n || rate <= 0.0 || (!levels.empty() && sinceLast < n / 4))
        return false;
    std::vector<std::complex<double>> a(n);
    double windowSum = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double x = static_cast<double>(i) / static_cast<double>(n - 1);
        const double w = 0.42 - 0.5 * std::cos(2.0 * kPi * x) + 0.08 * std::cos(4.0 * kPi * x);
        windowSum += w;
        a[i] = std::complex<double>(input[i] * w, 0.0);
    }
    fft(a);
    const double fs = hasFullScale && fullScaleValue > 0.0 ? fullScaleValue : 1.0;
    levels.assign(n / 2 + 1, -200.0f);
    peak = -1;
    for (size_t k = 0; k <= n / 2; ++k)
    {
        double amp = std::abs(a[k]) / windowSum;
        if (k != 0 && k != n / 2)
            amp *= 2.0;
        const double db = amp > 0.0 ? 20.0 * std::log10(amp / fs) : -200.0;
        levels[k] = static_cast<float>(std::max(db, -200.0));
        if (k > 0 && (peak < 0 || levels[k] > levels[static_cast<size_t>(peak)]))
            peak = static_cast<int>(k);
    }
    nyquist = rate / 2.0;
    fullScale = hasFullScale && fullScaleValue > 0.0;
    sinceLast = 0;
    return true;
}

ReaderPool::ReaderPool(std::function<void()> wake, daq::TypeManagerPtr typeManager)
    : wake_(wake)
    , typeManager_(std::move(typeManager))
    , reaper_(wake)
{
}

void ReaderPool::start(Feed& feed)
{
    auto handle = std::make_unique<ReaderHandle>();
    handle->shared = std::make_shared<FeedShared>();
    handle->shared->tickResolution = feed.descriptor.tickResolution;
    handle->shared->origin = feed.descriptor.origin;
    handle->shared->unit = feed.descriptor.unit;
    handle->signal = feed.signal;
    handle->signalId = feed.id;
    feed.kind = feed.descriptor.kind();
    feed.readerKey = feed.descriptor.readerKey();
    feed.failed = false;
    feed.failure.clear();
    if (feed.kind == ReaderKind::TimeSeries)
        handle->thread = std::thread(timeSeriesMain, handle->shared, feed.signal, wake_);
    else
        handle->thread = std::thread(valueMain, handle->shared, feed.signal, typeManager_, wake_);
    feed.reader = std::move(handle);
}

void ReaderPool::stop(Feed& feed)
{
    if (feed.reader)
        reaper_.retire(std::move(feed.reader));
}

void ReaderPool::clearData(Feed& feed)
{
    feed.window.clear();
    feed.rateTimes.clear();
    feed.rate = 0.0;
    feed.spectrum.clear();
    feed.receivedAny = false;
    feed.hasValue = false;
    feed.valueLines.clear();
    feed.arrayValues.clear();
    feed.lastValueSeq = 0;
}

void ReaderPool::reconcile(const std::vector<FeedSpec>& specs)
{
    std::map<std::string, const FeedSpec*> wanted;
    for (const auto& s : specs)
        wanted.emplace(key(s.consumer, s.id), &s);

    for (auto it = feeds_.begin(); it != feeds_.end();)
    {
        if (!wanted.count(it->first))
        {
            stop(*it->second);
            it = feeds_.erase(it);
        }
        else
            ++it;
    }

    for (const auto& [k, spec] : wanted)
    {
        auto& slot = feeds_[k];
        if (!slot)
        {
            slot = std::make_unique<Feed>();
            slot->consumer = spec->consumer;
            slot->id = spec->id;
        }
        Feed& feed = *slot;
        feed.name = spec->name;
        feed.signal = spec->signal;
        feed.history = spec->history;
        feed.wantSpectrum = spec->spectrum;
        feed.spectrum.setLines(spec->lines);
        const DescriptorInfo& d = spec->descriptor;
        feed.descriptor = d;
        if (!d.present)
            continue;
        bool invalidated = false;
        if (feed.reader)
        {
            std::lock_guard lock(feed.reader->shared->lock);
            invalidated = feed.reader->shared->invalidated;
            feed.reader->shared->tickResolution = d.tickResolution;
            feed.reader->shared->origin = d.origin;
        }
        const bool restart = !feed.reader || feed.failed || invalidated || d.readerKey() != feed.readerKey;
        if (restart)
        {
            stop(feed);
            clearData(feed);
            start(feed);
        }
        feed.window.evict(feed.history);
    }
}

Feed* ReaderPool::find(const std::string& consumer, const std::string& id)
{
    auto it = feeds_.find(key(consumer, id));
    return it == feeds_.end() ? nullptr : it->second.get();
}

void ReaderPool::drain(double now)
{
    for (auto& [k, feedPtr] : feeds_)
    {
        Feed& feed = *feedPtr;
        if (!feed.reader)
            continue;
        std::vector<double> times, values;
        bool jump = false;
        {
            FeedShared& sh = *feed.reader->shared;
            std::lock_guard lock(sh.lock);
            times.swap(sh.times);
            values.swap(sh.values);
            jump = sh.jump;
            sh.jump = false;
            if (sh.eventSeen)
            {
                sh.eventSeen = false;
                descriptorEvents_ = true;
            }
            if (sh.failed)
            {
                feed.failed = true;
                feed.failure = sh.failure;
            }
            if (sh.valueSeq != feed.lastValueSeq)
            {
                feed.lastValueSeq = sh.valueSeq;
                feed.hasValue = true;
                feed.valueLines = sh.valueLines;
                feed.valueHasTime = sh.valueHasTime;
                feed.valueTime = sh.valueTime;
                feed.arrayValues = sh.arrayValues;
                feed.lastDataAt = now;
                feed.receivedAny = true;
            }
        }
        if (jump)
        {
            feed.window.clear();
            feed.rateTimes.clear();
            feed.spectrum.clear();
        }
        if (times.empty())
            continue;
        feed.receivedAny = true;
        feed.lastDataAt = now;
        feed.window.append(times, values, feed.history);
        for (double t : times)
            feed.rateTimes.push_back(t);
        const double newest = feed.rateTimes.back();
        while (feed.rateTimes.size() > 2 && feed.rateTimes.front() < newest - 1.0)
            feed.rateTimes.pop_front();
        if (feed.rateTimes.size() >= 2)
        {
            const double span = feed.rateTimes.back() - feed.rateTimes.front();
            if (span > 0.0)
                feed.rate = static_cast<double>(feed.rateTimes.size() - 1) / span;
        }
        if (feed.wantSpectrum)
        {
            feed.spectrum.push(values);
            feed.spectrum.compute(feed.rate, feed.descriptor.fullScale(), feed.descriptor.hasRange);
        }
    }
}

bool ReaderPool::anyStreaming(double now) const
{
    for (const auto& [k, feed] : feeds_)
        if (feed->reader && feed->lastDataAt >= 0.0 && now - feed->lastDataAt < 0.5)
            return true;
    return false;
}

bool ReaderPool::takeDescriptorEvents()
{
    const bool seen = descriptorEvents_;
    descriptorEvents_ = false;
    return seen;
}

std::vector<std::string> ReaderPool::drainMessages()
{
    return reaper_.drainMessages();
}

void ReaderPool::shutdown()
{
    for (auto& [k, feed] : feeds_)
        stop(*feed);
    feeds_.clear();
    reaper_.shutdown(std::chrono::milliseconds(2500));
}
