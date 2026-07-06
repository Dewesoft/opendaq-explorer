#pragma once

#include <QWidget>
#include <QTimer>
#include <QPainter>
#include <QLabel>
#include <QVBoxLayout>
#include "ReaderThread.h"

class SignalPlotWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SignalPlotWidget(QWidget *parent = nullptr);
    ~SignalPlotWidget() override;

    void startReading(daq::ISignal* signal);
    void stopReading();
    void showPlaceholder(bool show);

    // Used by LivePlotsWidget to feed pre-drained samples without owning a reader.
    void appendSamples(const QVector<SamplePoint>& newSamples);
    void resetState();   // clears window + yMin/yMax without stopping any reader

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *e) override;

private Q_SLOTS:
    void onRenderTimer();

private:
    QWidget      *m_placeholder;
    ReaderThread *m_readerThread = nullptr;
    QTimer       *m_renderTimer;

    // Rolling window of samples (last 1 second)
    QVector<SamplePoint> m_window;
    int                  m_windowHead = 0;
    static constexpr double HISTORY_SECS = 1.0;
    static constexpr double Y_MARGIN     = 0.10;

    // Cached Y range — updated incrementally to avoid full scan every frame
    double m_yMin    =  1e300;
    double m_yMax    = -1e300;
    bool   m_yDirty  = true;   // true = must rescan (an extreme fell off the window)
};
