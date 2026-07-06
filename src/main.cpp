#include <QApplication>
#include <QIcon>
#include <QPixmap>
#include <QPainter>
#include <QPolygonF>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTimer>
#include "MainWindow.h"
#include "Theme.h"
#include "Log.h"
#include "StartupTrace.h"

static QIcon makeAppIcon()
{
    QPixmap px(64, 64);
    px.fill(Qt::transparent);
    QPainter p(&px);
    p.setRenderHint(QPainter::Antialiasing);

    // Dark rounded background
    p.setBrush(QColor(0x1A, 0x1A, 0x1A));
    p.setPen(QPen(QColor(0xF9, 0x73, 0x16, 100), 1.2));
    p.drawRoundedRect(QRectF(1, 1, 62, 62), 9, 9);

    // Subtle grid
    p.setPen(QPen(QColor(0x33, 0x33, 0x33), 0.7));
    for (int x = 16; x < 64; x += 16) p.drawLine(x, 6, x, 58);
    for (int y = 16; y < 64; y += 16) p.drawLine(6, y, 58, y);

    // DAQ stepped waveform — orange
    // Represents sampled / digitised signal (hold between samples)
    static const QPointF pts[] = {
        {7,44}, {15,44}, {15,22}, {23,22}, {23,38},
        {31,38}, {31,16}, {39,16}, {39,30},
        {47,30}, {47,20}, {57,20}
    };
    int n = static_cast<int>(sizeof(pts) / sizeof(pts[0]));
    QPolygonF poly;
    for (int i = 0; i < n; ++i) poly << pts[i];

    p.setPen(QPen(QColor(0xF9, 0x73, 0x16), 2.5,
                  Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(poly);

    // Sample dots at every horizontal-to-vertical transition
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xF9, 0x73, 0x16));
    for (int i = 0; i < n; i += 2)   // every other vertex = sample instant
        p.drawEllipse(pts[i], 2.4, 2.4);

    p.end();
    return QIcon(px);
}

int main(int argc, char *argv[])
{
    StartupTrace::t0();              // anchor the profiler clock
    TRACE("main: enter");

    // Force Fusion style before any widgets are created.
    // qmodernwindowsstyle.dll blocks on first polish() call (GDI/D2D init)
    // which deadlocks with our QPainter usage. Fusion is safe and works
    // with our custom QSS stylesheet.
    TRACE("main: before setStyle(Fusion)");
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    TRACE("main: after setStyle(Fusion)");

    QApplication app(argc, argv);
    TRACE("main: after QApplication ctor");
    app.setApplicationName("openDAQ Explorer");
    app.setOrganizationName("OpenDAQ");
    app.setApplicationVersion("1.0");
    TRACE("main: after app metadata");

    // Open log next to the executable
    AppLog::open("opendaq_explorer_log.txt");
    TRACE("main: after AppLog::open");
    LOG("main: QApplication created");

    // Theme is applied by MainWindow from saved QSettings (dark by default)
    LOG("main: constructing MainWindow...");
    TRACE("main: before MainWindow ctor");
    MainWindow window;
    TRACE("main: after MainWindow ctor");
    LOG("main: MainWindow constructed");

    // Defer the window icon to avoid blocking on QPainter during early init
    QTimer::singleShot(0, [&app]() { app.setWindowIcon(makeAppIcon()); });

    TRACE("main: before window.show()");
    window.show();
    TRACE("main: after window.show(), entering event loop");
    LOG("main: window shown, entering event loop");
    int ret = app.exec();
    LOG("main: event loop exited with code " << ret);
    return ret;
}
