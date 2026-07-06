#pragma once

#include <QObject>
#include <QList>
#include <QPair>
#include <opendaq/opendaq.h>
#include <QStringList>

// discoveryString  — key used in m_deviceMap and the UI
// candidates       — ordered list of connection strings to try (OPC-UA first)
struct ReconnectEntry {
    QString     discoveryString;
    QStringList candidates;   // try in order; first success wins
};

class ReconnectWorker : public QObject
{
    Q_OBJECT

public:
    explicit ReconnectWorker(daq::InstancePtr instance,
                             const QList<ReconnectEntry>& entries,
                             QObject *parent = nullptr);

public Q_SLOTS:
    void run();

Q_SIGNALS:
    // workedEndpoint is the candidate string that actually connected
    void deviceReconnected(QString discoveryString, bool success, QString workedEndpoint);
    void finished();

private:
    daq::InstancePtr      m_instance;
    QList<ReconnectEntry> m_entries;
};
