#include "SignalPlotWidget.h"
#include "Theme.h"
#include <QEvent>
#include <QVBoxLayout>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <mutex>

// --- Profiler -----------------------------------------------------------
static std::ofstream  g_profLog;
static std::mutex     g_profMutex;
static int            g_profFrame = 0;

static void profOpen()
{
    std::lock_guard<std::mutex> lk(g_profMutex);
    if (!g_profLog.is_open())
        g_profLog.open("C:/Users/Spectra/Documents/AIOpenDAQ_Demo_C/profile.csv",
                       std::ios::out | std::ios::trunc);
    if (g_profLog.is_open())
        g_profLog << "frame,section,us,wSize,wHead,n\n";
}

static void profLog(const char* section, qint64 us, int wSize=0, int wHead=0, int n=0)
{
    std::lock_guard<std::mutex> lk(g_profMutex);
    if (g_profLog.is_open())
        g_profLog << g_profFrame << ',' << section << ',' << us
                  << ',' << wSize << ',' << wHead << ',' << n << '\n';
}
// -----------------------------------------------------------------------

SignalPlotWidget::SignalPlotWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(400, 200);
    setAttribute(Qt::WA_OpaquePaintEvent);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    // Placeholder overlay
    m_placeholder = new QWidget(this);
    auto *phLayout = new QVBoxLayout(m_placeholder);
    phLayout->setAlignment(Qt::AlignCenter);
    auto *phLabel = new QLabel("\U0001F4C8\nSelect a channel to view live signal", m_placeholder);
    phLabel->setAlignment(Qt::AlignCenter);
    QFont phFont = phLabel->font();
    phFont.setPointSize(14);
    phLabel->setFont(phFont);
    phLayout->addWidget(phLabel);
    layout->addWidget(m_placeholder);

    // Render timer ~30 fps
    m_renderTimer = new QTimer(this);
    m_renderTimer->setInterval(33);
    connect(m_renderTimer, &QTimer::timeout, this, &SignalPlotWidget::onRenderTimer);

    showPlaceholder(true);
    profOpen();
}

SignalPlotWidget::~SignalPlotWidget()
{
    stopReading();
}

void SignalPlotWidget::startReading(daq::ISignal* signal)
{
    stopReading();
    showPlaceholder(false);
    resetState();

    m_readerThread = new ReaderThread(signal, this);
    m_readerThread->start();
    m_renderTimer->start();
}

void SignalPlotWidget::stopReading()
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

void SignalPlotWidget::showPlaceholder(bool show)
{
    m_placeholder->setVisible(show);
    if (!show) update();
}

void SignalPlotWidget::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::StyleChange)
        update();
}

void SignalPlotWidget::onRenderTimer()
{
    if (!m_readerThread) return;
    ++g_profFrame;
    QElapsedTimer t; t.start();

    auto newSamples = m_readerThread->drainSamples();
    profLog("drain", t.nsecsElapsed()/1000);
    t.restart();

    appendSamples(newSamples);
    profLog("update", t.nsecsElapsed()/1000, m_window.size(), m_windowHead);
}

void SignalPlotWidget::resetState()
{
    m_window.clear();
    m_windowHead = 0;
    m_yMin   =  1e300;
    m_yMax   = -1e300;
    m_yDirty = true;
    update();
}

void SignalPlotWidget::appendSamples(const QVector<SamplePoint>& newSamples)
{
    if (!newSamples.isEmpty()) {
        for (const auto &sp : newSamples) {
            if (sp.value < m_yMin) m_yMin = sp.value;
            if (sp.value > m_yMax) m_yMax = sp.value;
        }
        m_window.append(newSamples);
    }

    const int total = m_window.size();
    if (m_windowHead >= total) { update(); return; }

    double tCutoff = m_window.last().time - HISTORY_SECS;
    int lo = m_windowHead, hi = total;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (m_window[mid].time < tCutoff) lo = mid + 1;
        else hi = mid;
    }
    if (lo > m_windowHead) {
        if (!m_yDirty) {
            for (int i = m_windowHead; i < lo; ++i) {
                double v = m_window[i].value;
                if (v <= m_yMin || v >= m_yMax) { m_yDirty = true; break; }
            }
        }
        m_windowHead = lo;
    }

    if (m_windowHead > m_window.size() / 2) {
        m_window.remove(0, m_windowHead);
        m_windowHead = 0;
    }

    update();
}

void SignalPlotWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const QRectF widgetRect = rect();
    const int    PAD_L = 60, PAD_R = 16, PAD_T = 16, PAD_B = 36;
    const QRectF plotRect(PAD_L, PAD_T,
                          widgetRect.width()  - PAD_L - PAD_R,
                          widgetRect.height() - PAD_T - PAD_B);

    // Background
    p.fillRect(widgetRect, Theme::containerBg());
    p.fillRect(plotRect,   Theme::plotArea());

    // Plot border
    p.setPen(QPen(Theme::plotBorder(), 1));
    p.drawRect(plotRect);

    const int wHead = m_windowHead;
    const int wSize = m_window.size();
    if (m_placeholder->isVisible() || wHead >= wSize) return;

    QElapsedTimer pt; pt.start();

    // Y range — use cached values; only rescan when an extreme left the window
    if (m_yDirty) {
        m_yMin = m_window[wHead].value;
        m_yMax = m_window[wHead].value;
        for (int i = wHead + 1; i < wSize; ++i) {
            double v = m_window[i].value;
            if (v < m_yMin) m_yMin = v;
            if (v > m_yMax) m_yMax = v;
        }
        m_yDirty = false;
    }
    profLog("paint_yscan", pt.nsecsElapsed()/1000, wSize, wHead);
    pt.restart();
    // Keep 0 in the centre: expand range symmetrically around 0
    double absMax = std::max(std::abs(m_yMin), std::abs(m_yMax));
    if (absMax < 1e-10) absMax = 0.1;
    absMax *= (1.0 + Y_MARGIN);
    double yMin = -absMax;
    double yMax =  absMax;

    const double xMin = -HISTORY_SECS;
    const double xMax = 0.0;

    // Rebase at draw time: latest sample maps to t=0
    double tLatest = m_window[wSize - 1].time;

    auto toX = [&](double t) {
        return plotRect.left() + (t - tLatest - xMin) / (xMax - xMin) * plotRect.width();
    };
    auto toY = [&](double v) {
        return plotRect.bottom() - (v - yMin) / (yMax - yMin) * plotRect.height();
    };

    // Grid
    p.setPen(QPen(Theme::gridMajor(), 1, Qt::DashLine));
    profLog("paint_setup", pt.nsecsElapsed()/1000, wSize, wHead);
    pt.restart();
    const int NG = 5;
    for (int i = 1; i < NG; ++i) {
        double x = plotRect.left() + plotRect.width()  * i / NG;
        double y = plotRect.top()  + plotRect.height() * i / NG;
        p.drawLine(QPointF(x, plotRect.top()), QPointF(x, plotRect.bottom()));
        p.drawLine(QPointF(plotRect.left(), y), QPointF(plotRect.right(), y));
    }

    // Axis labels
    p.setPen(Theme::axisLabel());
    QFont lf = p.font(); lf.setPointSize(8); p.setFont(lf);
    for (int i = 0; i <= NG; ++i) {
        double t = xMin + (xMax - xMin) * i / NG;
        double x = plotRect.left() + plotRect.width() * i / NG;
        p.drawText(QRectF(x - 24, plotRect.bottom() + 4, 48, 20),
                   Qt::AlignHCenter, QString::number(t, 'f', 2) + "s");

        double v = yMin + (yMax - yMin) * i / NG;
        double y = plotRect.bottom() - plotRect.height() * i / NG;
        p.drawText(QRectF(0, y - 9, PAD_L - 4, 18),
                   Qt::AlignRight | Qt::AlignVCenter, QString::number(v, 'g', 4));
    }

    // Signal line — min-max decimation over live slice [wHead, wSize)
    const int n = wSize - wHead;
    profLog("paint_grid_labels", pt.nsecsElapsed()/1000, wSize, wHead);
    pt.restart();
    if (n < 2) return;

    const int pixelWidth = static_cast<int>(plotRect.width());
    const int maxPoints  = std::max(2, pixelWidth * 2);

    p.setClipRect(plotRect);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(Theme::accentColor(), 1));

    if (n <= maxPoints) {
        // Fewer points than pixels — draw each sample directly
        QPolygonF poly;
        poly.reserve(n);
        for (int i = wHead; i < wSize; ++i)
            poly.append(QPointF(toX(m_window[i].time), toY(m_window[i].value)));
        p.drawPolyline(poly);
    } else {
        // More points than pixels — one vertical segment per pixel column
        QVector<QLineF> lines;
        lines.reserve(pixelWidth);
        for (int col = 0; col < pixelWidth; ++col) {
            int iStart = wHead + (col * n) / pixelWidth;
            int iEnd   = wHead + ((col + 1) * n) / pixelWidth;
            if (iEnd > wSize) iEnd = wSize;
            if (iStart >= iEnd) continue;
            double vMin = m_window[iStart].value;
            double vMax = m_window[iStart].value;
            for (int k = iStart + 1; k < iEnd; ++k) {
                double v = m_window[k].value;
                if (v < vMin) vMin = v;
                if (v > vMax) vMax = v;
            }
            // Use pixel column centre directly — guarantees no gaps
            double cx = plotRect.left() + col + 0.5;
            double y0 = toY(vMax);   // vMax → smaller Y (top)
            double y1 = toY(vMin);   // vMin → larger  Y (bottom)
            if (y1 < y0 + 1.0) y1 = y0 + 1.0;  // ensure at least 1px for flat signal
            lines.append(QLineF(cx, y0, cx, y1));
        }
        p.drawLines(lines);
    }

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setClipping(false);
    profLog("paint_path", pt.nsecsElapsed()/1000, wSize, wHead, n);
}
