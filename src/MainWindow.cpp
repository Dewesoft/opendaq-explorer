#include "MainWindow.h"
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QTabBar>
#include <QCloseEvent>
#include "Theme.h"
#include "Log.h"
#include "ArrowComboBox.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_settings("OpenDAQ", "openDAQExplorer")
{
    // Apply saved theme before any widget is created
    {
        int t = m_settings.value("theme", 0).toInt();
        Theme::setDark(t == 0);
        qApp->setStyleSheet(t == 0 ? Theme::darkStyleSheet() : Theme::lightStyleSheet());
    }

    setWindowTitle("openDAQ Explorer");
    resize(1280, 800);

    LOG("MainWindow: creating QTabWidget");
    m_tabs           = new QTabWidget(this);
    LOG("MainWindow: creating DevicesTab");
    m_devicesTab     = new DevicesTab(this);
    LOG("MainWindow: creating ConfigurationTab");
    m_configTab      = new ConfigurationTab(this);
    LOG("MainWindow: creating LiveViewTab");
    m_liveViewTab    = new LiveViewTab(this);
    LOG("MainWindow: all tabs created");

    // Tab 1 — Devices
    m_tabs->addTab(m_devicesTab,  "\xF0\x9F\x93\xA1  Devices");
    // Tab 2 — Configuration
    m_tabs->addTab(m_configTab,   "\xE2\x9A\x99  Configuration");
    // Tab 3 — Live View
    m_tabs->addTab(m_liveViewTab, "\xF0\x9F\x93\x88  Live View");

    m_tabs->setTabPosition(QTabWidget::North);
    setCentralWidget(m_tabs);

    // ── Theme selector corner widget ──────────────────────────────────────
    QWidget     *cornerWidget = new QWidget(this);
    QHBoxLayout *cornerLayout = new QHBoxLayout(cornerWidget);
    cornerLayout->setContentsMargins(4, 2, 10, 2);
    cornerLayout->setSpacing(6);
    QLabel *themeLabel = new QLabel("Theme:", cornerWidget);
    m_themeCombo = new ArrowComboBox(cornerWidget);
    m_themeCombo->addItem("\u2B1B Dark  (Black / Orange)");
    m_themeCombo->addItem("\u2B1C Light  (White / Blue)");
    cornerLayout->addWidget(themeLabel);
    cornerLayout->addWidget(m_themeCombo);
    m_tabs->setCornerWidget(cornerWidget, Qt::TopRightCorner);
    connect(m_themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onThemeChanged);
    // ─────────────────────────────────────────────────────────────────────

    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::onTabChanged);

    // Share the openDAQ instance between tabs
    m_configTab->setDevicesTab(m_devicesTab);
    m_liveViewTab->setDevicesTab(m_devicesTab);
    LOG("MainWindow: restoring window state");
    restoreWindowState();
    LOG("MainWindow: constructor done");
}

MainWindow::~MainWindow() = default;

void MainWindow::onThemeChanged(int index)
{
    Theme::setDark(index == 0);
    qApp->setStyleSheet(index == 0 ? Theme::darkStyleSheet() : Theme::lightStyleSheet());
    m_settings.setValue("theme", index);
}

void MainWindow::onTabChanged(int index)
{
    LOG("onTabChanged: index=" << index);
    m_settings.setValue("lastTab", index);
    if (index == 0) {
        m_devicesTab->onTabActivated();
    } else if (index == 1) {
        m_configTab->onTabActivated();
    } else if (index == 2) {
        m_liveViewTab->onTabActivated();
    }
    LOG("onTabChanged: done");
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveWindowState();
    event->accept();
}

void MainWindow::restoreWindowState()
{
    LOG("restoreWindowState: start, has geometry=" << m_settings.contains("geometry"));
    if (m_settings.contains("geometry")) {
        restoreGeometry(m_settings.value("geometry").toByteArray());
        LOG("restoreWindowState: geometry restored");
    }
    if (m_settings.value("maximized", false).toBool()) {
        LOG("restoreWindowState: showMaximized");
        showMaximized();
    }
    // Sync the combo to the saved theme (theme already applied in constructor)
    m_themeCombo->setCurrentIndex(m_settings.value("theme", 0).toInt());
    int lastTab = m_settings.value("lastTab", 0).toInt();
    LOG("restoreWindowState: lastTab=" << lastTab << ", calling setCurrentIndex");
    m_tabs->setCurrentIndex(lastTab);
    LOG("restoreWindowState: setCurrentIndex done, calling onTabChanged");
    // Trigger tab logic for the restored active tab
    onTabChanged(lastTab);
}

void MainWindow::saveWindowState()
{
    m_settings.setValue("geometry",  saveGeometry());
    m_settings.setValue("maximized", isMaximized());
    m_settings.setValue("lastTab",   m_tabs->currentIndex());
    m_settings.setValue("theme",     m_themeCombo->currentIndex());
}
