#pragma once

#include <QObject>
#include <QThread>
#include <opendaq/opendaq.h>
#include <vector>
#include <string>

struct DeviceInfo {
    QString name;
    QString connectionString;
};

class ScanWorker : public QObject
{
    Q_OBJECT

public:
    explicit ScanWorker(daq::InstancePtr instance, QObject *parent = nullptr);

public Q_SLOTS:
    void run();

Q_SIGNALS:
    void scanFinished(QList<DeviceInfo> devices);
    void errorOccurred(QString message);

private:
    daq::InstancePtr m_instance;
};
