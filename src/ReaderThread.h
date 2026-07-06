#pragma once

#include <QObject>
#include <QThread>
#include <QMutex>
#include <QVector>
#include <opendaq/opendaq.h>

struct SamplePoint {
    double time;   // relative seconds (negative, approaching 0)
    double value;
};

class ReaderThread : public QThread
{
    Q_OBJECT

public:
    explicit ReaderThread(daq::ISignal* signal, QObject *parent = nullptr);
    ~ReaderThread() override;

    void stop();

    // Drain all buffered samples; caller must hold no lock — uses internal mutex
    QVector<SamplePoint> drainSamples();

protected:
    void run() override;

private:
    daq::SignalPtr        m_signal;   // AddRef'd in ctor; valid across threads (just a refcount)
    QMutex                m_mutex;
    QVector<SamplePoint>  m_buffer;
    volatile bool         m_running = true;

    // Called once at the top of run() on the reader thread
    double computeTickResolution() const;
};
