#include "ReconnectWorker.h"
#include "Log.h"
#include <opendaq/client_type.h>
#include <coretypes/bb_exception.h>

ReconnectWorker::ReconnectWorker(daq::InstancePtr instance,
                                 const QList<ReconnectEntry>& entries,
                                 QObject *parent)
    : QObject(parent)
    , m_instance(std::move(instance))
    , m_entries(entries)
{}

void ReconnectWorker::run()
{
    // Use saved candidates only — avoids a concurrent getAvailableDevices() call
    // that would race with ScanWorker on the same openDAQ instance.
    LOG("ReconnectWorker: reconnecting " << m_entries.size() << " device(s)");
    for (const ReconnectEntry& entry : m_entries) {
        const QString& discoveryStr = entry.discoveryString;

        LOG("ReconnectWorker: candidates for " << discoveryStr.toStdString() << ":");
        for (const auto &c : entry.candidates) LOG("  " << c.toStdString());

        bool ok = false;
        QString workedEndpoint;
        for (const QString &cs : entry.candidates) {
            LOG("ReconnectWorker: trying " << cs.toStdString());
            try {
                m_instance.addDevice(daq::String(cs.toStdString()));
                ok = true;
                workedEndpoint = cs;
                LOG("ReconnectWorker: reconnected OK with " << cs.toStdString());
                break;
            } catch (const daq::DaqException &ex) {
                LOG("ReconnectWorker: FAILED " << cs.toStdString()
                    << " code=0x" << std::hex << static_cast<unsigned>(ex.getErrCode()) << std::dec
                    << ": " << ex.what());
            } catch (const std::exception &ex) {
                LOG("ReconnectWorker: FAILED " << cs.toStdString() << ": " << ex.what());
            } catch (...) {
                LOG("ReconnectWorker: FAILED " << cs.toStdString() << ": unknown");
            }
        }
        emit deviceReconnected(discoveryStr, ok, workedEndpoint);
    }
    LOG("ReconnectWorker: finished");
    emit finished();
}
