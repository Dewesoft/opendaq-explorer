#include "ReaderThread.h"
#include <opendaq/opendaq.h>

ReaderThread::ReaderThread(daq::ISignal* signal, QObject *parent)
    : QThread(parent)
    , m_signal(signal)
{
    // Reader and tick resolution are computed inside run() on the reader thread.
    // openDAQ stream readers must be created and used on the same thread.
}

ReaderThread::~ReaderThread()
{
    stop();
    if (!wait(5000)) {
        // Thread failed to stop in time — detach to avoid use-after-free.
        // The thread will eventually terminate on its own once m_running is seen.
        terminate();
        wait(1000);
    }
}

void ReaderThread::stop()
{
    m_running = false;
}

double ReaderThread::computeTickResolution() const
{
    // seconds = tick * (numerator / denominator)
    try {
        auto domainSig = m_signal.getDomainSignal();
        if (domainSig.assigned()) {
            auto desc = domainSig.getDescriptor();
            if (desc.assigned()) {
                auto tickRes = desc.getTickResolution();
                if (tickRes.assigned()) {
                    int64_t num = tickRes.getNumerator();
                    int64_t den = tickRes.getDenominator();
                    if (num > 0 && den > 0)
                        return static_cast<double>(num) / static_cast<double>(den);
                }
            }
        }
    } catch (...) {}
    return 1e-9; // nanosecond fallback
}

void ReaderThread::run()
{
    // Create the reader HERE, on the background thread, so all openDAQ
    // reader operations happen on the same thread (avoids any thread-affinity issues).
    daq::StreamReaderPtr reader;
    try {
        reader = daq::StreamReader<double, int64_t>(m_signal);
    } catch (...) {
        return; // can't read if construction fails
    }

    const double m_tickToSec = computeTickResolution();

    constexpr size_t CHUNK      = 10000;   // up to 10k samples per read call
    constexpr int    MAX_BUFFER = 500000;  // ~5s at 100kHz
    std::vector<double>  values(CHUNK);
    std::vector<int64_t> domain(CHUNK);

    int64_t tick0      = 0;
    bool    firstBatch = true;

    while (m_running) {
        // Drain ALL available samples before sleeping — prevents lag at high rates
        for (;;) {
            size_t count = CHUNK;
            try {
                reader.readWithDomain(values.data(), domain.data(), &count);
            } catch (...) {
                count = 0;
            }
            if (count == 0) break;

            if (firstBatch) {
                tick0      = domain[0];
                firstBatch = false;
            }

            QVector<SamplePoint> batch;
            batch.reserve(static_cast<int>(count));
            for (size_t i = 0; i < count; ++i) {
                double tSec = static_cast<double>(domain[i] - tick0) * m_tickToSec;
                batch.append({tSec, values[i]});
            }

            QMutexLocker locker(&m_mutex);
            m_buffer.append(batch);
            if (m_buffer.size() > MAX_BUFFER)
                m_buffer.remove(0, m_buffer.size() - MAX_BUFFER);
        }

        msleep(1); // 1ms sleep — keeps CPU low while still responsive
    }
}

QVector<SamplePoint> ReaderThread::drainSamples()
{
    QMutexLocker locker(&m_mutex);
    QVector<SamplePoint> out;
    out.swap(m_buffer);
    return out;
}
