#pragma once

#include <QMainWindow>
#include <QTabWidget>
#include <QComboBox>
#include <QSettings>
#include "DevicesTab.h"
#include "ConfigurationTab.h"
#include "LiveViewTab.h"

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private Q_SLOTS:
    void onTabChanged(int index);
    void onThemeChanged(int index);

private:
    void restoreWindowState();
    void saveWindowState();

    QTabWidget          *m_tabs;
    DevicesTab          *m_devicesTab;
    ConfigurationTab    *m_configTab;
    LiveViewTab         *m_liveViewTab;
    QComboBox           *m_themeCombo;
    QSettings            m_settings;
};
