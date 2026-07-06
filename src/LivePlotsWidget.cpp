#include "LivePlotsWidget.h"
#include "SignalPlotWidget.h"
#include "ReaderThread.h"
#include <opendaq/opendaq.h>
#include <QVBoxLayout>
#include <cmath>

LivePlotsWidget::LivePlotsWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    m_splitter = new QSplitter(Qt::Vertical, this);
    m_splitter->setHandleWidth(4);

    m_timePlot = new SignalPlotWidget(m_splitter);
    m_fftPlot  = new FftPlotWidget(m_splitter);

    m_splitter->addWidget(m_timePlot);
    m_splitter->addWidget(m_fftPlot);
    m_splitter->setSizes({500, 250});
    m_splitter->setStretchFactor(0, 2);
    m_splitter->setStretchFactor(1, 1);

    lay->addWidget(m_splitter);

    m_renderTimer = new QTimer(this);
    m_renderTimer->setInterval(33);   // ~30 fps
    connect(m_renderTimer, &QTimer::timeout, this, &LivePlotsWidget::onRenderTimer);
}

LivePlotsWidget::~LivePlotsWidget()
{
    stopReading();
}

void LivePlotsWidget::startReading(daq::ISignal *signal)
{
    stopReading();

    // Read the channel's full-scale linear amplitude for dBFS normalization.
    // e.g. SIRIUS-X AI channel range [-10, 10] V → maxAmplitude = 10.0.
    m_maxAmplitude = 1.0;
    try {
        daq::SignalPtr sig(signal);
        auto desc = sig.getDescriptor();
        if (desc.assigned()) {
            auto range = desc.getValueRange();
            if (range.assigned()) {
                double hi = std::abs((double)range.getHighValue());
                if (hi > 0.0)
                    m_maxAmplitude = hi;
            }
        }
    } catch (...) {}

    m_sampleRate = 0.0;
    m_fftBuffer.clear();

    // Prepare the time-domain plot (no reader — we feed it externally)
    m_timePlot->showPlaceholder(false);
    m_timePlot->resetState();
    m_fftPlot->showPlaceholder(false);

    m_readerThread = new ReaderThread(signal, this);
    m_readerThread->start();
    m_renderTimer->start();
}

void LivePlotsWidget::stopReading()
{
    m_renderTimer->stop();
    if (m_readerThread) {
        m_readerThread->stop();
        if (!m_readerThread->wait(5000)) {
            m_readerThread->terminate();
            m_readerThread->wait(1000);
        }
        delete m_readerThread;
        m_readerThread = nullptr;
    }
}

void LivePlotsWidget::showPlaceholder(bool show)
{
    m_timePlot->showPlaceholder(show);
    m_fftPlot->showPlaceholder(show);
}

void LivePlotsWidget::onRenderTimer()
{
    if (!m_readerThread) return;

    auto newSamples = m_readerThread->drainSamples();
    if (newSamples.isEmpty()) return;

    // ── Sample rate estimation from consecutive timestamps ────────────────
    if (newSamples.size() >= 2) {
        double span = newSamples.last().time - newSamples.first().time;
        if (span > 0.0)
            m_sampleRate = (newSamples.size() - 1) / span;
    }

    // ── Time-domain plot ──────────────────────────────────────────────────
    m_timePlot->appendSamples(newSamples);

    // ── FFT accumulator ───────────────────────────────────────────────────
    for (const auto &sp : newSamples)
        m_fftBuffer.push_back(sp.value);

    // Keep only the latest FFT_SIZE samples to bound memory
    if ((int)m_fftBuffer.size() > 2 * FFT_SIZE) {
        const int drop = (int)m_fftBuffer.size() - FFT_SIZE;
        m_fftBuffer.erase(m_fftBuffer.begin(), m_fftBuffer.begin() + drop);
    }

    // Compute FFT once we have a full block
    if ((int)m_fftBuffer.size() >= FFT_SIZE && m_sampleRate > 0.0)
        m_fftPlot->updateFft(m_fftBuffer, m_sampleRate, m_maxAmplitude);
}
