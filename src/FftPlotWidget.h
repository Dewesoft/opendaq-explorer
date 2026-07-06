#pragma once

#include <QWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QMouseEvent>
#include <vector>
#include <complex>

// Displays a one-sided FFT spectrum (2048-point Blackman window) in dB.
// Call updateFft() from the render thread; it computes the FFT and triggers repaint.
class FftPlotWidget : public QWidget
{
    Q_OBJECT

public:
    explicit FftPlotWidget(QWidget *parent = nullptr);

    // Feed the latest sample block. Requires at least FFT_SIZE samples.
    // sampleRateHz sets the x-axis.
    // maxAmplitude is the channel's full-scale linear value (e.g. 10.0 for ±10 V);
    // a full-scale sine maps to 0 dBFS; the display range is -100 to 0 dBFS.
    void updateFft(const std::vector<double>& samples,
                   double sampleRateHz,
                   double maxAmplitude);

    void showPlaceholder(bool show);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *ev) override;
    void changeEvent(QEvent *e) override;

private Q_SLOTS:
    void onEditFinished();

private:
    static constexpr int FFT_SIZE = 2048;
    static constexpr int PAD_L = 56, PAD_R = 12, PAD_T = 10, PAD_B = 28;

    QWidget       *m_placeholder;
    QVector<float> m_magnitudes;   // dBFS magnitudes for FFT_SIZE/2 bins
    double         m_sampleRate = 0.0;

    // Y range (editable, persisted via QSettings)
    double         m_yTopDb = 0.0;
    double         m_yBotDb = -100.0;

    // Inline Y-axis label editor
    QLineEdit     *m_editLine   = nullptr;
    bool           m_editingTop = true;

    QRectF topLabelRect() const;
    QRectF botLabelRect() const;
    void   showEditor(const QRectF &rect, double currentVal);

    // Reusable FFT work buffer (avoids per-frame allocation)
    std::vector<std::complex<double>> m_fftBuf;
};
