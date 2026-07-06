#pragma once

#include <QWidget>
#include <QSplitter>
#include <QTimer>
#include <vector>
#include "FftPlotWidget.h"

// Forward declarations — keep opendaq and ReaderThread headers out of moc's reach
class SignalPlotWidget;
class ReaderThread;
namespace daq { class ISignal; }

// Drop-in replacement for SignalPlotWidget in LiveViewTab.
// Stacks time-domain (top) and FFT (bottom) plots in a vertical splitter.
// Owns one ReaderThread and feeds both sub-plots from it.
class LivePlotsWidget : public QWidget
{
    Q_OBJECT

public:
    explicit LivePlotsWidget(QWidget *parent = nullptr);
    ~LivePlotsWidget() override;

    // Same interface as SignalPlotWidget — LiveViewTab uses these three calls.
    void startReading(daq::ISignal *signal);
    void stopReading();
    void showPlaceholder(bool show);

private Q_SLOTS:
    void onRenderTimer();

private:
    QSplitter        *m_splitter;
    SignalPlotWidget *m_timePlot;
    FftPlotWidget    *m_fftPlot;

    ReaderThread     *m_readerThread = nullptr;
    QTimer           *m_renderTimer;

    std::vector<double> m_fftBuffer;   // rolling accumulator for FFT
    double              m_sampleRate   = 0.0;
    double              m_maxAmplitude = 1.0;  // channel full-scale linear value (e.g. 10.0 for ±10 V)

    static constexpr int FFT_SIZE = 2048;
};
