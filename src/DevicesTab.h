#pragma once

#include <QWidget>
#include <QListWidget>
#include <QStackedWidget>
#include <QLabel>
#include <QSettings>
#include <QThread>
#include <opendaq/opendaq.h>
#include <QMap>
#include "ScanWorker.h"
#include "ReconnectWorker.h"

class DevicesTab : public QWidget
{
    Q_OBJECT

public:
    explicit DevicesTab(QWidget *parent = nullptr);
    ~DevicesTab() override;

    void onTabActivated();

    // Returns connected devices (for LiveViewTab)
    QList<QPair<QString, daq::DevicePtr>> connectedDevices() const;

    // Shared selection memory — persisted in QSettings, emits selectionChanged
    void setLastSelectedName(const QString &name);
    QString lastSelectedName() const { return m_lastSelectedName; }

Q_SIGNALS:
    void devicesChanged();
    void selectionChanged(const QString &componentName);

private Q_SLOTS:
    void onScanFinished(QList<DeviceInfo> devices);
    void onScanError(QString message);
    void onItemClicked(QListWidgetItem *item);
    void onReconnectDeviceResult(QString connectionString, bool success, QString workedEndpoint);
    void onReconnectFinished();

private:
    void showScanning(bool show);
    void startScan();
    void startReconnect();
    void toggleConnection(const QString& connectionString);
    void updateItemIcon(QListWidgetItem* item, bool connected);
    void saveConnectedDevices();

    daq::InstancePtr         m_instance;
    QStackedWidget          *m_stack;
    QListWidget             *m_listWidget;
    QWidget                 *m_overlay;
    QLabel                  *m_scanLabel;
    QSettings                m_settings;
    QThread                 *m_workerThread    = nullptr;
    bool                     m_scanDone        = false;

    // discovery string -> device ptr (null = disconnected)
    QMap<QString, daq::DevicePtr> m_deviceMap;
    // discovery string -> actual endpoint that successfully connected
    QMap<QString, QString> m_resolvedEndpoints;
    // list item -> discovery/connection string
    QMap<QListWidgetItem*, QString> m_itemConnStr;

    QString m_lastSelectedName;
};
