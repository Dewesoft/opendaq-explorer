#include "FftPlotWidget.h"
#include "Theme.h"
#include <QPainter>
#include <QSettings>
#include <QKeyEvent>
#include <cmath>
#include <algorithm>

static constexpr double FFT_PI = 3.14159265358979323846;

// ─── Cooley-Tukey radix-2 in-place DFT ──────────────────────────────────────
static void fftInPlace(std::complex<double>* x, int N)
{
    // Bit-reversal permutation
    for (int i = 1, j = 0; i < N; ++i) {
        int bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    // Butterfly stages
    for (int len = 2; len <= N; len <<= 1) {
        double ang = -2.0 * FFT_PI / len;
        std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (int i = 0; i < N; i += len) {
            std::complex<double> w(1.0, 0.0);
            const int half = len / 2;
            for (int j = 0; j < half; ++j) {
                auto u = x[i + j];
                auto v = x[i + j + half] * w;
                x[i + j]        = u + v;
                x[i + j + half] = u - v;
                w *= wlen;
            }
        }
    }
}

// ─── Constructor ─────────────────────────────────────────────────────────────
FftPlotWidget::FftPlotWidget(QWidget *parent)
    : QWidget(parent)
    , m_fftBuf(FFT_SIZE)
{
    setMinimumSize(400, 120);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);

    // Load persisted Y range
    QSettings s("OpenDAQ", "openDAQExplorer");
    m_yTopDb = s.value("FftPlot/yTopDb",   0.0).toDouble();
    m_yBotDb = s.value("FftPlot/yBotDb", -100.0).toDouble();
    if (m_yTopDb <= m_yBotDb) { m_yTopDb = 0.0; m_yBotDb = -100.0; }

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);

    m_placeholder = new QWidget(this);
    auto *phLay = new QVBoxLayout(m_placeholder);
    phLay->setAlignment(Qt::AlignCenter);
    auto *lbl = new QLabel("FFT — awaiting data", m_placeholder);
    lbl->setAlignment(Qt::AlignCenter);
    phLay->addWidget(lbl);
    lay->addWidget(m_placeholder);

    // Inline Y-axis label editor (hidden until a boundary label is clicked)
    m_editLine = new QLineEdit(this);
    m_editLine->hide();
    m_editLine->setFixedHeight(18);
    m_editLine->setAlignment(Qt::AlignRight);
    m_editLine->setStyleSheet(QString("QLineEdit { background:%1; color:%2; border:1px solid %2; font-size:8pt; padding:0 2px; }").arg(Theme::containerBg().name(), Theme::accentColor().name()));
    connect(m_editLine, &QLineEdit::editingFinished,
            this, &FftPlotWidget::onEditFinished);
    m_editLine->installEventFilter(this);
}

// ─── Data feed ───────────────────────────────────────────────────────────────
void FftPlotWidget::showPlaceholder(bool show)
{
    m_placeholder->setVisible(show);
    if (!show) update();
}

void FftPlotWidget::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::StyleChange && m_editLine) {
        m_editLine->setStyleSheet(
            QString("QLineEdit { background:%1; color:%2; border:1px solid %2; font-size:8pt; padding:0 2px; }")
            .arg(Theme::containerBg().name(), Theme::accentColor().name()));
        update();
    }
}

void FftPlotWidget::updateFft(const std::vector<double>& samples,
                               double sampleRateHz,
                               double maxAmplitude)
{
    if ((int)samples.size() < FFT_SIZE || sampleRateHz <= 0.0) return;

    m_sampleRate = sampleRateHz;
    const double fsAmplitude = (maxAmplitude > 0.0) ? maxAmplitude : 1.0;

    const int start = (int)samples.size() - FFT_SIZE;

    // Apply Blackman window and fill the complex FFT buffer
    double windowSum = 0.0;
    for (int i = 0; i < FFT_SIZE; ++i) {
        double w = 0.42
                 - 0.5  * std::cos(2.0 * FFT_PI * i / (FFT_SIZE - 1))
                 + 0.08 * std::cos(4.0 * FFT_PI * i / (FFT_SIZE - 1));
        m_fftBuf[i] = { samples[start + i] * w, 0.0 };
        windowSum += w;
    }

    fftInPlace(m_fftBuf.data(), FFT_SIZE);

    // One-sided amplitude spectrum in dBFS.
    // scale: 2/(windowSum) gives linear amplitude; dividing by fsAmplitude
    // maps full-scale sine → 1.0 → 0 dBFS.
    const int    bins  = FFT_SIZE / 2;
    const double scale = 2.0 / (windowSum > 0.0 ? windowSum : 1.0) / fsAmplitude;

    m_magnitudes.resize(bins);
    for (int i = 0; i < bins; ++i) {
        double mag = std::abs(m_fftBuf[i]) * scale;
        m_magnitudes[i] = (float)(20.0 * std::log10(std::max(mag, 1e-300)));
    }

    update();
}

// ─── Paint ───────────────────────────────────────────────────────────────────
void FftPlotWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRect  wr  = rect();
    const int PAD_L = 56, PAD_R = 12, PAD_T = 10, PAD_B = 28;
    const QRectF pr(PAD_L, PAD_T,
                    wr.width()  - PAD_L - PAD_R,
                    wr.height() - PAD_T - PAD_B);

    p.fillRect(wr, Theme::containerBg());
    p.fillRect(pr.toRect(), Theme::plotArea());
    p.setPen(QPen(Theme::plotBorder(), 1));
    p.drawRect(pr);

    if (m_placeholder->isVisible() || m_magnitudes.isEmpty() || m_sampleRate <= 0.0)
        return;

    // Fixed dBFS range: 0 dBFS (full scale) at top, -100 dBFS at bottom
    const double yTop = m_yTopDb;
    const double yBot = m_yBotDb;
    const double fMax = m_sampleRate * 0.5;

    auto toX = [&](double f)  {
        return pr.left() + (f / fMax) * pr.width();
    };
    auto toY = [&](double db) {
        return pr.bottom() - (db - yBot) / (yTop - yBot) * pr.height();
    };

    // Dashed grid
    p.setPen(QPen(Theme::gridMajor(), 1, Qt::DashLine));
    const int NG = 5;
    for (int i = 1; i < NG; ++i) {
        double x = pr.left() + pr.width()  * i / NG;
        double y = pr.top()  + pr.height() * i / NG;
        p.drawLine(QPointF(x, pr.top()),    QPointF(x, pr.bottom()));
        p.drawLine(QPointF(pr.left(), y),   QPointF(pr.right(), y));
    }

    // Axis labels
    p.setPen(Theme::axisLabel());
    QFont lf = p.font(); lf.setPointSize(8); p.setFont(lf);

    for (int i = 0; i <= NG; ++i) {
        // X axis — frequency
        double f = fMax * i / NG;
        double x = pr.left() + pr.width() * i / NG;
        QString fs = f >= 1000.0
            ? QString::number(f / 1000.0, 'f', f < 10000.0 ? 1 : 0) + "k"
            : QString::number((int)f);
        p.drawText(QRectF(x - 24, pr.bottom() + 3, 48, 18),
                   Qt::AlignHCenter, fs + "Hz");

        // Y axis — dB level (top/bottom boundary labels are clickable)
        double db = yBot + (yTop - yBot) * i / NG;
        double y  = pr.bottom() - pr.height() * i / NG;
        p.setPen((i == 0 || i == NG) ? Theme::textColor() : Theme::axisLabel());
        p.drawText(QRectF(0, y - 9, PAD_L - 4, 18),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QString::number((int)std::round(db)) + "dB");
        p.setPen(Theme::axisLabel());  // restore for X labels
    }

    // Small label
    p.setPen(Theme::mutedText());
    QFont sf = p.font(); sf.setPointSize(7); p.setFont(sf);
    p.drawText(QRectF(pr.left() + 4, pr.top() + 2, 120, 12),
               Qt::AlignLeft, "FFT 2048 Blackman");

    // Spectrum — solid orange polyline, one point per FFT bin
    p.setClipRect(pr);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(Theme::accentColor(), 1.5));

    const int bins = m_magnitudes.size();
    const double binToFreq = m_sampleRate / (2.0 * bins);
    QPolygonF poly;
    poly.reserve(bins);
    for (int i = 0; i < bins; ++i) {
        double f  = i * binToFreq;
        double cx = pr.left() + (f / fMax) * pr.width();
        double y  = std::clamp(toY((double)m_magnitudes[i]), pr.top(), pr.bottom());
        poly.append(QPointF(cx, y));
    }
    p.drawPolyline(poly);
    p.setClipping(false);
}

// ─── Y-axis label hit areas ───────────────────────────────────────────────────
QRectF FftPlotWidget::topLabelRect() const
{
    return QRectF(0, PAD_T - 9, PAD_L - 4, 18);
}

QRectF FftPlotWidget::botLabelRect() const
{
    return QRectF(0, height() - PAD_B - 9, PAD_L - 4, 18);
}

// ─── Mouse handling ───────────────────────────────────────────────────────────
void FftPlotWidget::mouseMoveEvent(QMouseEvent *e)
{
    QPointF pos = e->position();
    if (topLabelRect().contains(pos) || botLabelRect().contains(pos))
        setCursor(Qt::PointingHandCursor);
    else
        unsetCursor();
}

void FftPlotWidget::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    QPointF pos = e->position();
    if (topLabelRect().contains(pos)) {
        m_editingTop = true;
        showEditor(topLabelRect(), m_yTopDb);
    } else if (botLabelRect().contains(pos)) {
        m_editingTop = false;
        showEditor(botLabelRect(), m_yBotDb);
    }
}

void FftPlotWidget::showEditor(const QRectF &rect, double currentVal)
{
    m_editLine->setText(QString::number((int)std::round(currentVal)));
    m_editLine->setGeometry(
        (int)rect.x(), (int)rect.y(),
        (int)rect.width(), (int)rect.height());
    m_editLine->show();
    m_editLine->selectAll();
    m_editLine->setFocus();
}

void FftPlotWidget::onEditFinished()
{
    if (!m_editLine->isVisible()) return;
    m_editLine->hide();

    bool ok;
    double val = m_editLine->text().toDouble(&ok);
    if (!ok) { update(); return; }

    if (m_editingTop) {
        m_yTopDb = val;
        if (m_yTopDb <= m_yBotDb) m_yBotDb = m_yTopDb - 10.0;
    } else {
        m_yBotDb = val;
        if (m_yBotDb >= m_yTopDb) m_yTopDb = m_yBotDb + 10.0;
    }

    QSettings s("OpenDAQ", "openDAQExplorer");
    s.setValue("FftPlot/yTopDb", m_yTopDb);
    s.setValue("FftPlot/yBotDb", m_yBotDb);
    update();
}

bool FftPlotWidget::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_editLine && ev->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(ev);
        if (ke->key() == Qt::Key_Escape) {
            m_editLine->blockSignals(true);
            m_editLine->hide();
            m_editLine->blockSignals(false);
            update();
            return true;
        }
    }
    return QWidget::eventFilter(obj, ev);
}
